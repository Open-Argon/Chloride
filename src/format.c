/*
 * SPDX-FileCopyrightText: 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

// The Argon formatter (argon --format).
//
// It works on the lexer's tokens, so strings, template strings and comments
// are never misread. It only changes whitespace: the spacing inside lines,
// the indentation, runs of blank lines, and line breaks inside brackets.
//
//   - indentation becomes 4 spaces per level
//   - one space around binary operators, after commas and keywords, none
//     inside brackets, before calls and indexes or around '.'
//   - trailing comments get at least two spaces before the '#'
//   - trailing whitespace goes, at most two blank lines in a row are kept,
//     and the file ends with one newline
//   - a line longer than the line length is split inside its widest
//     brackets, one item per line (a template's $( ... ) only as a last
//     resort); lines are never joined
//
// The parser only compares indentation widths, so each line's new width is
// chosen to compare with every enclosing line's new width the same way the
// old widths did. As a final check the output is compiled again: it must
// give the same tokens and the same bytecode (positions aside). If it does
// not, the file is formatted again without splitting lines, and if that
// fails too nothing is changed.

#include "format.h"
#include "hashmap/hashmap.h"
#include "dynamic_array/darray.h"
#include "err.h"
#include "import.h"
#include "lexer/lexer.h"
#include "lexer/token.h"
#include "memory.h"
#include "parser/parser.h"
#include "translator/translator.h"
#include "runtime/objects/exceptions/exceptions.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define INDENT_WIDTH 4
#define MAX_BLANK_LINES 2
#define COMMENT_GAP 2

typedef struct {
  char *data;
  size_t length;
  size_t capacity;
} Buffer;

static void buffer_put(Buffer *buffer, const char *text, size_t length) {
  if (buffer->length + length + 1 > buffer->capacity) {
    while (buffer->length + length + 1 > buffer->capacity)
      buffer->capacity = buffer->capacity ? buffer->capacity * 2 : 4096;
    buffer->data = realloc(buffer->data, buffer->capacity);
    if (!buffer->data) {
      fprintf(stderr, "argon: out of memory\n");
      exit(1);
    }
  }
  memcpy(buffer->data + buffer->length, text, length);
  buffer->length += length;
  buffer->data[buffer->length] = '\0';
}

static void buffer_puts(Buffer *buffer, const char *text) {
  buffer_put(buffer, text, strlen(text));
}

static void buffer_spaces(Buffer *buffer, size_t count) {
  for (size_t i = 0; i < count; i++)
    buffer_put(buffer, " ", 1);
}

static bool lex_source(char *path, const char *source, size_t length,
                       DArray *tokens, ArErr *err) {
  char *content = checked_malloc(length + 1);
  memcpy(content, source, length);
  content[length] = '\0';
  darray_init(tokens, sizeof(Token));
  LexerState state = {path, content, 0, 0, {}, -1, tokens};
  *err = lexer(state);
  free(content);
  if (is_error(err)) {
    darray_free(tokens, free_token);
    return false;
  }
  return true;
}

// --- indentation ---

typedef struct {
  size_t old_width;
  size_t new_width;
} Level;

typedef struct {
  Level *items;
  size_t size;
  size_t capacity;
} Levels;

static int compare(size_t a, size_t b) { return a < b ? -1 : a > b; }

// The new width for a line indented old_width, given the enclosing levels.
// *keep is how many levels stay (the rest are closed by this line) and
// *push whether the line opens a new level.
static size_t place_line(Levels *levels, size_t old_width, size_t *keep,
                         bool *push) {
  size_t n = levels->size;
  size_t closed_width = SIZE_MAX;
  while (n > 1 && levels->items[n - 1].old_width > old_width) {
    closed_width = levels->items[n - 1].new_width;
    n--;
  }
  Level *top = &levels->items[n - 1];
  *keep = n;
  if (top->old_width == old_width) {
    *push = false;
    return top->new_width;
  }
  *push = true;
  size_t width = top->new_width + INDENT_WIDTH;
  // a line between two levels (only possible inside brackets) must stay
  // between them
  if (closed_width != SIZE_MAX && width >= closed_width)
    width = closed_width - 1;
  return width;
}

// Whether the new width compares with every enclosing level as the old did.
static bool placement_is_safe(Levels *levels, size_t old_width,
                              size_t new_width) {
  for (size_t i = 0; i < levels->size; i++) {
    if (compare(old_width, levels->items[i].old_width) !=
        compare(new_width, levels->items[i].new_width))
      return false;
  }
  return true;
}

// The same for a line inside brackets: the parser only checks it is not to
// the left of an enclosing block.
static bool continuation_is_safe(Levels *levels, size_t old_width,
                                 size_t new_width) {
  for (size_t i = 0; i < levels->size; i++) {
    if ((old_width >= levels->items[i].old_width) !=
        (new_width >= levels->items[i].new_width))
      return false;
  }
  return true;
}

static void push_level(Levels *levels, Level level) {
  if (levels->size == levels->capacity) {
    levels->capacity *= 2;
    levels->items = realloc(levels->items, levels->capacity * sizeof(Level));
    if (!levels->items) {
      fprintf(stderr, "argon: out of memory\n");
      exit(1);
    }
  }
  levels->items[levels->size++] = level;
}

// A run of lines whose indentation the parser reads: the file, or the body
// of a `do` opened inside brackets, e.g. run(() = do ...).
typedef struct {
  size_t depth;       // the bracket depth its lines start at
  size_t levels_size; // levels.size when it opened
} Block;

// --- spacing ---

typedef struct {
  int kind;           // '(', '[', '{', or 'T' for a template's $( ... )
  int ternaries;      // '?' seen without their ':'
  size_t line_indent; // the new indentation of the line that opened it
} Bracket;

#define MAX_BRACKETS 1024

typedef struct {
  Bracket top_level;
  Bracket items[MAX_BRACKETS];
  size_t size;
  int previous;        // the previous token's type (0 at the start)
  int before_previous; // the one before it
  bool tight_after;    // no space after the previous token
  size_t line_indent;  // the current line's new indentation
} Spacing;

static bool ends_operand(int type) {
  switch (type) {
  case TOKEN_IDENTIFIER:
  case TOKEN_NUMBER:
  case TOKEN_STRING:
  case TOKEN_TRUE:
  case TOKEN_FALSE:
  case TOKEN_NULL:
  case TOKEN_RPAREN:
  case TOKEN_RBRACKET:
  case TOKEN_RBRACE:
  case TOKEN_TEMPLATE_END:
    return true;
  default:
    return false;
  }
}

static Bracket *innermost(Spacing *spacing) {
  if (!spacing->size)
    return &spacing->top_level;
  size_t index = spacing->size <= MAX_BRACKETS ? spacing->size : MAX_BRACKETS;
  return &spacing->items[index - 1];
}

static void open_bracket(Spacing *spacing, int kind) {
  if (spacing->size < MAX_BRACKETS)
    spacing->items[spacing->size] = (Bracket){kind, 0, spacing->line_indent};
  spacing->size++;
}

// The bracket at depth (1 = outermost).
static Bracket *bracket_at(Spacing *spacing, size_t depth) {
  if (depth == 0)
    return &spacing->top_level;
  return &spacing->items[(depth <= MAX_BRACKETS ? depth : MAX_BRACKETS) - 1];
}

static bool is_closer(int type) {
  return type == TOKEN_RPAREN || type == TOKEN_RBRACKET ||
         type == TOKEN_RBRACE || type == TOKEN_TEMPLATE_EXPR_END;
}

static void close_bracket(Spacing *spacing) {
  if (spacing->size)
    spacing->size--;
}

// One token as written: its text and whether a space goes before it.
typedef struct {
  const char *text;
  size_t length;
  size_t width;  // in characters
  bool space;    // a space before it (unless it starts a line)
  int bracket;   // '(', '[', '{', 'T' for an opening bracket, else 0
  bool closer;   // a closing bracket
  bool comma;
  long match;    // for a bracket, the index of its partner in the line
  bool newline;  // the text runs over more than one line
  bool grouping; // parentheses in an expression, e.g. a * (b + c)
} Piece;

// Whether a token is an operator, after which '(' only groups.
static bool is_operator(int type) {
  return (type >= TOKEN_CARET && type <= TOKEN_PLUS_ASSIGN) ||
         type == TOKEN_NOT || type == TOKEN_EXCLAMATION ||
         type == TOKEN_QUESTION || type == TOKEN_COLON;
}

static size_t text_width(const char *text, size_t length) {
  size_t width = 0;
  for (size_t i = 0; i < length; i++)
    if (((unsigned char)text[i] & 0xC0) != 0x80)
      width++;
  return width;
}

// Decides how one token is written.
static Piece make_piece(Spacing *spacing, Token *token) {
  int type = token->type;
  int previous = spacing->previous;
  bool tight_before = false;
  bool tight_after = false;
  const char *text = token->value;

  switch (type) {
  case TOKEN_RPAREN:
  case TOKEN_RBRACKET:
  case TOKEN_RBRACE:
    tight_before = true;
    close_bracket(spacing);
    break;
  case TOKEN_TEMPLATE_EXPR_END:
    tight_before = true;
    tight_after = true; // back in the template's text
    close_bracket(spacing);
    break;
  case TOKEN_LPAREN:
  case TOKEN_LBRACKET:
    tight_before = ends_operand(previous); // a call or an index
    tight_after = true;
    open_bracket(spacing, type == TOKEN_LPAREN ? '(' : '[');
    break;
  case TOKEN_LBRACE:
    tight_after = true;
    open_bracket(spacing, '{');
    break;
  case TOKEN_TEMPLATE_START:
  case TOKEN_TEMPLATE_TEXT:
    tight_before = type == TOKEN_TEMPLATE_TEXT;
    tight_after = true;
    break;
  case TOKEN_TEMPLATE_EXPR_START:
    tight_before = true;
    tight_after = true;
    open_bracket(spacing, 'T');
    break;
  case TOKEN_TEMPLATE_END:
    tight_before = true;
    break;
  case TOKEN_COMMA:
    tight_before = true;
    break;
  case TOKEN_DOT:
    tight_before = true;
    tight_after = true;
    break;
  case TOKEN_EXCLAMATION:
    tight_after = true;
    break;
  case TOKEN_MINUS:
  case TOKEN_PLUS:
    if (!ends_operand(previous))
      tight_after = true; // unary
    break;
  case TOKEN_STAR:
    if (!ends_operand(previous))
      tight_after = true; // *args, **kwargs
    break;
  case TOKEN_QUESTION:
    innermost(spacing)->ternaries++;
    break;
  case TOKEN_COLON: {
    Bracket *bracket = innermost(spacing);
    if (bracket->ternaries > 0) {
      bracket->ternaries--; // a ? b : c
    } else if (bracket->kind == '[') {
      tight_before = true; // a slice
      tight_after = true;
    } else {
      tight_before = true; // {key: value}
    }
    break;
  }
  case TOKEN_ASSIGN:
    // name=value in a call or a parameter list
    if (innermost(spacing)->kind == '(' && previous == TOKEN_IDENTIFIER &&
        (spacing->before_previous == TOKEN_LPAREN ||
         spacing->before_previous == TOKEN_COMMA)) {
      tight_before = true;
      tight_after = true;
    }
    break;
  case TOKEN_NOT_IN:
    text = "not in";
    break;
  case TOKEN_ELSE_IF:
    text = "else if";
    break;
  default:
    break;
  }

  Piece piece = {0};
  piece.text = text;
  piece.length = strlen(text);
  piece.width = text_width(text, piece.length);
  piece.space = !tight_before && !spacing->tight_after;
  piece.newline = memchr(text, '\n', piece.length) != NULL;
  piece.closer = is_closer(type);
  piece.comma = type == TOKEN_COMMA;
  piece.match = -1;
  piece.grouping = type == TOKEN_LPAREN && is_operator(previous);
  if (type == TOKEN_LPAREN)
    piece.bracket = '(';
  else if (type == TOKEN_LBRACKET)
    piece.bracket = '[';
  else if (type == TOKEN_LBRACE)
    piece.bracket = '{';
  else if (type == TOKEN_TEMPLATE_EXPR_START)
    piece.bracket = 'T';

  spacing->before_previous = previous;
  spacing->previous = type;
  spacing->tight_after = tight_after;
  return piece;
}

// --- splitting long lines ---

typedef struct {
  Buffer *out;
  Piece *pieces;
  size_t line_length;
} Wrap;

static size_t flat_width(Wrap *wrap, size_t from, size_t to) {
  size_t width = 0;
  for (size_t k = from; k < to; k++)
    width += wrap->pieces[k].width + (k > from && wrap->pieces[k].space);
  return width;
}

static void write_flat(Wrap *wrap, size_t from, size_t to) {
  for (size_t k = from; k < to; k++) {
    if (k > from && wrap->pieces[k].space)
      buffer_put(wrap->out, " ", 1);
    buffer_put(wrap->out, wrap->pieces[k].text, wrap->pieces[k].length);
  }
}

static void new_line(Wrap *wrap, size_t indent) {
  buffer_put(wrap->out, "\n", 1);
  buffer_spaces(wrap->out, indent);
}

// Writes pieces [from, to), which start a line indented `indent` (already
// written), splitting them over several lines if they do not fit.
static void write_wrapped(Wrap *wrap, size_t from, size_t to, size_t indent) {
  Piece *p = wrap->pieces;
  if (indent + flat_width(wrap, from, to) <= wrap->line_length) {
    write_flat(wrap, from, to);
    return;
  }

  // the brackets to split: the widest pair at the top level, preferring
  // anything to a template's $( ... )
  long best = -1;
  size_t best_width = 0;
  long depth = 0;
  for (size_t k = from; k < to; k++) {
    if (p[k].closer) {
      if (depth > 0)
        depth--;
      continue;
    }
    if (!p[k].bracket)
      continue;
    depth++;
    if (depth != 1 || p[k].match < 0 || (size_t)p[k].match >= to ||
        (size_t)p[k].match == k + 1 || p[k].grouping)
      continue;
    size_t width = flat_width(wrap, k, (size_t)p[k].match + 1);
    bool template_only = p[k].bracket == 'T';
    bool best_template = best >= 0 && p[best].bracket == 'T';
    if (best < 0 || (best_template && !template_only) ||
        (best_template == template_only && width >= best_width)) {
      best = (long)k;
      best_width = width;
    }
  }
  if (best < 0) {
    write_flat(wrap, from, to);
    return;
  }
  size_t open = (size_t)best;
  size_t close = (size_t)p[open].match;

  // f({ ... }) and f([ ... ]): split the inner brackets, keeping the outer
  // ones on the same lines
  while (p[open].bracket != 'T' && open + 1 < close &&
         p[open + 1].bracket && p[open + 1].bracket != 'T' &&
         p[open + 1].match == (long)close - 1 && close - 1 > open + 2) {
    open++;
    close--;
  }

  write_flat(wrap, from, open + 1);
  if (p[open].bracket == 'T') {
    // `text $(` / expression) text`
    new_line(wrap, indent + INDENT_WIDTH);
    write_wrapped(wrap, open + 1, close, indent + INDENT_WIDTH);
    write_flat(wrap, close, to);
    return;
  }
  // one item per line
  size_t start = open + 1;
  depth = 0;
  for (size_t k = open + 1; k <= close; k++) {
    if (k < close) {
      if (p[k].bracket)
        depth++;
      else if (p[k].closer)
        depth--;
      if (!(p[k].comma && depth == 0))
        continue;
    }
    size_t end = k < close ? k + 1 : close; // with its comma
    if (end > start) {
      new_line(wrap, indent + INDENT_WIDTH);
      write_wrapped(wrap, start, end, indent + INDENT_WIDTH);
    }
    start = k + 1;
  }
  new_line(wrap, indent);
  write_wrapped(wrap, close, to, indent);
}

// --- checking the result ---

static bool same_tokens(DArray *a, DArray *b) {
  size_t i = 0, j = 0;
  for (;;) {
    while (i < a->size && (((Token *)darray_get(a, i))->type == TOKEN_INDENT ||
                           ((Token *)darray_get(a, i))->type == TOKEN_NEW_LINE))
      i++;
    while (j < b->size && (((Token *)darray_get(b, j))->type == TOKEN_INDENT ||
                           ((Token *)darray_get(b, j))->type == TOKEN_NEW_LINE))
      j++;
    if (i == a->size || j == b->size)
      return i == a->size && j == b->size;
    Token *x = darray_get(a, i++);
    Token *y = darray_get(b, j++);
    if (x->type != y->type)
      return false;
    if (x->type != TOKEN_NOT_IN && x->type != TOKEN_ELSE_IF &&
        strcmp(x->value, y->value) != 0)
      return false;
  }
}

// The code's bytecode and constants, compiled with every position set to the
// same value, so code that differs only in layout gives the same bytes.
static bool fingerprint(char *path, const char *source, size_t length,
                        Buffer *print) {
  DArray tokens;
  ArErr err = no_err;
  if (!lex_source(path, source, length, &tokens, &err))
    return false;
  for (size_t i = 0; i < tokens.size; i++) {
    Token *token = darray_get(&tokens, i);
    token->line = 1;
    token->column = 1;
    // the parser reads token lengths, which formatting only changes for
    // these two (`not   in` becomes `not in`)
    if (token->type == TOKEN_NOT_IN)
      token->length = 6;
    else if (token->type == TOKEN_ELSE_IF)
      token->length = 7;
  }
  DArray ast;
  darray_init(&ast, sizeof(ParsedValue));
  err = parser(path, &ast, &tokens, false);
  darray_free(&tokens, free_token);
  if (is_error(&err)) {
    darray_free(&ast, (void (*)(void *))free_parsed);
    return false;
  }
  Translated translated = init_translator(path);
  err = translate(&translated, &ast);
  darray_free(&ast, (void (*)(void *))free_parsed);
  bool ok = !is_error(&err);
  if (ok) {
    buffer_put(print, translated.bytecode.data,
               translated.bytecode.size * translated.bytecode.element_size);
    buffer_put(print, "\0constants\0", 11);
    buffer_put(print, translated.constants.data, translated.constants.size);
  }
  darray_free(&translated.bytecode, NULL);
  free(translated.constants.data);
  hashmap_free(translated.constants.hashmap, NULL);
  return ok;
}

// --- the formatter ---

// One formatting pass over the tokens. Returns the output, or sets
// *unsafe_line when a line cannot be re-indented safely.
static Buffer format_pass(const char *source, size_t length, DArray *tokens_in,
                          size_t line_length, size_t *unsafe_line_out) {
  DArray tokens = *tokens_in;

  // where each line starts, to turn a token's line and column into an offset
  size_t line_count = 1;
  for (size_t i = 0; i < length; i++)
    if (source[i] == '\n')
      line_count++;
  size_t *line_starts = checked_malloc(line_count * sizeof(size_t));
  line_starts[0] = 0;
  for (size_t i = 0, line = 1; i < length; i++)
    if (source[i] == '\n')
      line_starts[line++] = i + 1;
#define OFFSET(token) (line_starts[(token)->line - 1] + (token)->column - 1)

  Buffer out = {0};
  buffer_puts(&out, "");
  Levels levels = {checked_malloc(16 * sizeof(Level)), 1, 16};
  levels.items[0] = (Level){0, 0};
  struct {
    Block *items;
    size_t size;
    size_t capacity;
  } blocks = {checked_malloc(8 * sizeof(Block)), 1, 8};
  blocks.items[0] = (Block){0, 1};
  Spacing spacing = {0};
  size_t blank_lines = 0;
  bool written = false;
  size_t i = 0;
  size_t line_offset = 0;
  size_t unsafe_line = 0;
  Piece *pieces = NULL;
  size_t pieces_capacity = 0;

  while (i < tokens.size || line_offset < length) {
    // one line: [INDENT] tokens... [NEW_LINE]
    size_t old_width = 0;
    size_t content_start = line_offset;
    Token *token = i < tokens.size ? darray_get(&tokens, i) : NULL;
    if (token && token->type == TOKEN_INDENT) {
      old_width = token->length;
      content_start = OFFSET(token) + token->length;
      i++;
    }
    size_t first = i;
    while (i < tokens.size &&
           ((Token *)darray_get(&tokens, i))->type != TOKEN_NEW_LINE)
      i++;
    size_t last = i; // exclusive
    bool has_code = last > first;
    // (not the NEW_LINE's column: the lexer does not count skipped comments)
    size_t line_end =
        i < tokens.size
            ? line_starts[((Token *)darray_get(&tokens, i))->line] - 1
            : length;
    size_t code_end = content_start;
    if (has_code) {
      Token *final = darray_get(&tokens, last - 1);
      code_end = OFFSET(final) + final->length;
    }

    // a comment is all that can follow the last token
    const char *comment = NULL;
    size_t comment_length = 0;
    size_t comment_gap = 0;
    for (size_t k = code_end; k < line_end; k++) {
      if (source[k] == '#') {
        comment = source + k;
        comment_length = line_end - k;
        while (comment_length && (comment[comment_length - 1] == ' ' ||
                                  comment[comment_length - 1] == '\t' ||
                                  comment[comment_length - 1] == '\r'))
          comment_length--;
        comment_gap = k - code_end;
        break;
      }
    }

    if (!has_code && !comment) {
      blank_lines++;
    } else {
      if (written)
        for (size_t k = 0; k < blank_lines && k < MAX_BLANK_LINES; k++)
          buffer_put(&out, "\n", 1);
      blank_lines = 0;

      // brackets still open at the start of the line, and how many of them
      // its first tokens close
      size_t depth = spacing.size;
      size_t closing = 0;
      while (first + closing < last && closing < depth &&
             is_closer(((Token *)darray_get(&tokens, first + closing))->type))
        closing++;
      if (has_code) {
        // blocks inside brackets that are closed now
        while (blocks.size > 1 &&
               blocks.items[blocks.size - 1].depth > depth - closing) {
          levels.size = blocks.items[blocks.size - 1].levels_size;
          blocks.size--;
        }
      }
      Block *block = &blocks.items[blocks.size - 1];
      bool block_line = closing == 0 && depth == block->depth;

      size_t new_width;
      if (block_line || depth <= block->depth) {
        size_t keep;
        bool push;
        new_width = place_line(&levels, old_width, &keep, &push);
        if (has_code) {
          if (!unsafe_line &&
              !placement_is_safe(&levels, old_width, new_width))
            unsafe_line = ((Token *)darray_get(&tokens, first))->line;
          levels.size = keep;
          if (push)
            push_level(&levels, (Level){old_width, new_width});
        }
      } else {
        // a line inside brackets: one step in from the line that opened
        // them, or level with it when the line starts by closing them
        Bracket *bracket = bracket_at(&spacing, depth);
        new_width = bracket->line_indent + (closing ? 0 : INDENT_WIDTH);
        if (has_code && !unsafe_line &&
            !continuation_is_safe(&levels, old_width, new_width))
          unsafe_line = ((Token *)darray_get(&tokens, first))->line;
      }
      spacing.line_indent = new_width;
      buffer_spaces(&out, new_width);

      size_t count = last - first;
      if (count > pieces_capacity) {
        pieces_capacity = count * 2;
        pieces = realloc(pieces, pieces_capacity * sizeof(Piece));
        if (!pieces) {
          fprintf(stderr, "argon: out of memory\n");
          exit(1);
        }
      }
      // pair up the brackets opened and closed on this line
      long open_stack[MAX_BRACKETS];
      size_t open_count = 0;
      bool splittable = line_length > 0;
      for (size_t k = 0; k < count; k++) {
        pieces[k] = make_piece(&spacing, darray_get(&tokens, first + k));
        if (pieces[k].newline)
          splittable = false;
        if (pieces[k].bracket) {
          if (open_count < MAX_BRACKETS)
            open_stack[open_count] = (long)k;
          open_count++;
        } else if (pieces[k].closer && open_count) {
          open_count--;
          if (open_count < MAX_BRACKETS) {
            pieces[k].match = open_stack[open_count];
            pieces[open_stack[open_count]].match = (long)k;
          }
        }
      }
      // (a bracket left open continues on the next lines, which are
      // indented from this one, so such a line is not split)
      if (open_count)
        splittable = false;
      Wrap wrap = {&out, pieces, splittable ? line_length : SIZE_MAX};
      if (count)
        write_wrapped(&wrap, 0, count, new_width);

      // a `do` at the end of a line inside brackets starts a block there
      if (has_code &&
          ((Token *)darray_get(&tokens, last - 1))->type == TOKEN_DO &&
          spacing.size > blocks.items[blocks.size - 1].depth) {
        if (blocks.size == blocks.capacity) {
          blocks.capacity *= 2;
          blocks.items = realloc(blocks.items, blocks.capacity * sizeof(Block));
        }
        blocks.items[blocks.size++] = (Block){spacing.size, levels.size};
        push_level(&levels, (Level){old_width, new_width});
      }

      if (comment) {
        if (has_code)
          buffer_spaces(&out, comment_gap > COMMENT_GAP ? comment_gap
                                                         : COMMENT_GAP);
        buffer_put(&out, comment, comment_length);
      }
      buffer_put(&out, "\n", 1);
      written = true;
    }

    if (i < tokens.size) {
      line_offset = line_end + 1; // past the NEW_LINE
      i++;
    } else {
      line_offset = length;
    }
  }
#undef OFFSET

  free(pieces);
  free(levels.items);
  free(blocks.items);
  free(line_starts);
  *unsafe_line_out = unsafe_line;
  return out;
}

// Whether formatted code means the same as the original: the same tokens
// and the same bytecode.
static bool same_code(char *path, DArray *tokens, Buffer *original_print,
                      Buffer *formatted) {
  DArray check;
  ArErr err = no_err;
  if (!lex_source(path, formatted->data, formatted->length, &check, &err))
    return false;
  bool same = same_tokens(tokens, &check);
  darray_free(&check, free_token);
  if (!same)
    return false;
  Buffer print = {0};
  same = fingerprint(path, formatted->data, formatted->length, &print) &&
         print.length == original_print->length &&
         memcmp(print.data, original_print->data, print.length) == 0;
  free(print.data);
  return same;
}

char *format_argon_source(char *path, const char *source, size_t length,
                          size_t line_length, size_t *out_length, ArErr *err) {
  // refuse to format code that does not parse
  compile_argon_source(path, source, length, false, err);
  if (is_error(err))
    return NULL;

  DArray tokens;
  if (!lex_source(path, source, length, &tokens, err))
    return NULL;
  Buffer original_print = {0};
  if (!fingerprint(path, source, length, &original_print)) {
    darray_free(&tokens, free_token);
    *err = create_err(InternalError, "could not compile the code to check it");
    return NULL;
  }

  // with lines split, and if that goes wrong, without
  size_t unsafe_line = 0;
  Buffer out = {0};
  bool done = false;
  for (int attempt = 0; attempt < 2 && !done; attempt++) {
    if (attempt == 1 && line_length == 0)
      break;
    free(out.data);
    out = format_pass(source, length, &tokens, attempt ? 0 : line_length,
                      &unsafe_line);
    if (unsafe_line)
      break;
    done = same_code(path, &tokens, &original_print, &out);
  }
  darray_free(&tokens, free_token);
  free(original_print.data);

  if (unsafe_line) {
    free(out.data);
    *err = path_specific_create_err(
        unsafe_line, 1, 1, path, InternalError,
        "the formatter cannot re-indent this line without changing the code");
    return NULL;
  }
  if (!done) {
    free(out.data);
    *err = create_err(InternalError,
                      "the formatter would have changed the code, so the "
                      "file was left alone (please report this)");
    return NULL;
  }
  *out_length = out.length;
  return out.data;
}
