/*
 * SPDX-FileCopyrightText: 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

// The Argon formatter (argon --format).
//
// It works on the lexer's tokens, so strings, template strings and comments
// are never misread, and it keeps every line where it is: it only changes
// the whitespace inside lines, the indentation, and runs of blank lines.
//
//   - indentation becomes 4 spaces per level
//   - one space around binary operators, after commas and keywords, none
//     inside brackets, before calls and indexes or around '.'
//   - trailing comments get at least two spaces before the '#'
//   - trailing whitespace goes, at most two blank lines in a row are kept,
//     and the file ends with one newline
//
// The parser only compares indentation widths, so each line's new width is
// chosen to compare with every enclosing line's new width the same way the
// old widths did. As a final check the output is lexed and parsed again: it
// must give the same tokens, or nothing is changed.

#include "format.h"
#include "dynamic_array/darray.h"
#include "err.h"
#include "import.h"
#include "lexer/lexer.h"
#include "lexer/token.h"
#include "memory.h"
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

// Writes one token, with the space before it.
static void write_token(Buffer *out, Spacing *spacing, Token *token,
                        bool first_on_line) {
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

  if (!first_on_line && !tight_before && !spacing->tight_after)
    buffer_put(out, " ", 1);
  buffer_puts(out, text);

  spacing->before_previous = previous;
  spacing->previous = type;
  spacing->tight_after = tight_after;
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

// --- the formatter ---

char *format_argon_source(char *path, const char *source, size_t length,
                          size_t *out_length, ArErr *err) {
  // refuse to format code that does not parse
  compile_argon_source(path, source, length, false, err);
  if (is_error(err))
    return NULL;

  DArray tokens;
  if (!lex_source(path, source, length, &tokens, err))
    return NULL;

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

      for (size_t k = first; k < last; k++)
        write_token(&out, &spacing, darray_get(&tokens, k), k == first);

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

  free(levels.items);
  free(blocks.items);
  free(line_starts);

  if (unsafe_line) {
    darray_free(&tokens, free_token);
    free(out.data);
    *err = path_specific_create_err(
        unsafe_line, 1, 1, path, InternalError,
        "the formatter cannot re-indent this line without changing the code");
    return NULL;
  }

  // the result must have the same tokens and still parse
  DArray check;
  ArErr check_err = no_err;
  bool same = lex_source(path, out.data, out.length, &check, &check_err) &&
              same_tokens(&tokens, &check);
  if (!is_error(&check_err))
    darray_free(&check, free_token);
  darray_free(&tokens, free_token);
  if (same) {
    compile_argon_source(path, out.data, out.length, false, &check_err);
    same = !is_error(&check_err);
  }
  if (!same) {
    free(out.data);
    *err = create_err(InternalError,
                      "the formatter would have changed the code, so the "
                      "file was left alone (please report this)");
    return NULL;
  }

  *out_length = out.length;
  return out.data;
}
