/*
 * SPDX-FileCopyrightText: 2025, 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "parser.h"
#include "../dynamic_array/darray.h"
#include "../err.h"
#include "../lexer/token.h"
#include "../runtime/objects/exceptions/exceptions.h"
#include "array/array.h"
#include "assignable/access/access.h"
#include "assignable/assign/assign.h"
#include "assignable/call/call.h"
#include "assignable/identifier/identifier.h"
#include "assignable/item/item.h"
#include "break/break.h"
#include "class/class.h"
#include "conditional_expression/conditional_expression.h"
#include "continue/continue.h"
#include "declaration/declaration.h"
#include "delete/delete.h"
#include "dictionary/dictionary.h"
#include "dowrap/dowrap.h"
#include "for/for.h"
#include "function/function.h"
#include "if/if.h"
#include "import/import.h"
#include "literals/literals.h"
#include "negation/negation.h"
#include "not/not.h"
#include "number/number.h"
#include "operations/operations.h"
#include "parentheses-and-anonymous-function/parentheses-and-anonymous-function.h"
#include "range/range.h"
#include "return/return.h"
#include "string/string.h"
#include "throw/throw.h"
#include "trycatch/trycatch.h"
#include "while/while.h"
#include "with/with.h"
#include <gmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ArErr error_if_finished(char *file, DArray *tokens, size_t *index) {
  if ((*index) >= tokens->size) {
    Token *token = darray_get(tokens, tokens->size - 1);
    return path_specific_create_err(token->line, token->column, token->length,
                                    file, SyntaxError,
                                    "more code was expected");
  }
  return no_err;
}

// Whether the `?` at `question` is followed (past any newlines) by `,` or
// `)`, i.e. it ends a `name?` parameter/argument rather than starting the
// middle of a conditional expression such as `(name ? a : b)`.
bool question_ends_argument(DArray *tokens, size_t question) {
  size_t i = question + 1;
  skip_newlines_and_indents(tokens, &i);
  if (i >= tokens->size)
    return false;
  Token *next = darray_get(tokens, i);
  return next->type == TOKEN_COMMA || next->type == TOKEN_RPAREN;
}

size_t skip_newlines_and_indents(DArray *tokens, size_t *index) {
  bool passed = false;
  size_t count = 0;
  while (!passed && (*index) < tokens->size) {
    Token *token = darray_get(tokens, *index);
    switch (token->type) {
    case TOKEN_NEW_LINE:
    case TOKEN_INDENT:
      count++;
      (*index)++;
      break;
    default:
      passed = true;
    }
  }
  return count;
}

ParsedValueReturn parse_token_full(char *file, DArray *tokens, size_t *index,
                                   bool inline_flag, bool process_operations) {
  Token *token = darray_get(tokens, *index);

  ParsedValueReturn output;

  if (!inline_flag) {
    switch (token->type) {
    case TOKEN_IF:
      return parse_if(file, tokens, index);
    case TOKEN_TRY:
      return parse_try(file, tokens, index);
    case TOKEN_WITH:
      return parse_with(file, tokens, index);
    case TOKEN_WHILE:
      return parse_while(file, tokens, index);
    case TOKEN_FOREVER:
      return parse_forever(file, tokens, index);
    case TOKEN_FOR:
      return parse_for(file, tokens, index);
    case TOKEN_THROW:
      return parse_throw(file, tokens, index);
    case TOKEN_RETURN:
      return parse_return(file, tokens, index);
    case TOKEN_CONTINUE:
      return parse_continue(tokens, index);
    case TOKEN_BREAK:
      return parse_break(tokens, index);
    case TOKEN_DELETE:
      return parse_delete(file, tokens, index);
    case TOKEN_LET:
      return parse_declaration(file, tokens, index);
    case TOKEN_CLASS:
      return parse_class(file, tokens, index);
    case TOKEN_IMPORT:
      return parse_import(file, tokens, index);
    default:
      break;
    };
  }
  switch (token->type) {
  case TOKEN_TRUE:
    (*index)++;
    output = (ParsedValueReturn){no_err, parse_true()};
    break;
  case TOKEN_FALSE:
    (*index)++;
    output = (ParsedValueReturn){no_err, parse_false()};
    break;
  case TOKEN_NULL:
    (*index)++;
    output = (ParsedValueReturn){no_err, parse_null()};
    break;
  case TOKEN_STRING:
    (*index)++;
    output = parse_string(file, token, true);
    break;
  case TOKEN_NEW_LINE:
    (*index)++;
    return (ParsedValueReturn){no_err, NULL};
  case TOKEN_INDENT:;
    Token *token_indent = token;
    if (strlen(token->value) > 0 && (*index + 1) < tokens->size) {
      token = darray_get(tokens, (*index) + 1);
      if (token->type != TOKEN_NEW_LINE) {
        return (ParsedValueReturn){
            path_specific_create_err(token_indent->line, token_indent->column,
                                     token_indent->length, file, SyntaxError,
                                     "unexpected indent"),
            NULL};
      }
    }
    (*index)++;
    return (ParsedValueReturn){no_err, NULL};
  case TOKEN_IDENTIFIER:
    (*index)++;
    output = parse_identifier(token);
    break;
  case TOKEN_NUMBER:
    (*index)++;
    output = parse_number(token, file);
    break;
  case TOKEN_DO:
    output = parse_dowrap(file, tokens, index);
    break;
  case TOKEN_MINUS:
    output = parse_negation(file, tokens, index);
    break;
  case TOKEN_LBRACKET:
    output = parse_array(file, tokens, index);
    break;
  case TOKEN_LPAREN:
    output = parse_parentheses(file, tokens, index);
    break;
  case TOKEN_LBRACE:
    output = parse_dictionary(file, tokens, index);
    break;
  case TOKEN_EXCLAMATION:
    output = parse_not(file, tokens, index);
    break;
  case TOKEN_TEMPLATE_START:
    output = parse_template(file, tokens, index, NULL);
    break;
  default:
    return (ParsedValueReturn){
        path_specific_create_err(token->line, token->column, token->length,
                                 file, SyntaxError, "unexpected token"),
        NULL};
  }

  // LHS required
  bool passed = false;
  while (!passed && (*index) < tokens->size) {
    if (is_error(&output.err)) {
      return output;
    }
    size_t temp_index = *index;
    bool new_line = skip_newlines_and_indents(tokens, index) > 0;
    if ((*index)>=tokens->size) {
      *index = temp_index;
      break;
    }
    token = darray_get(tokens, *index);
    // `.` and operators may continue an expression on the next line, but a
    // call, an index or a tagged template must start on the same line:
    // otherwise `(...)`, `[...]` or a template on a line of its own would
    // be applied to the line before it
    if (new_line && (token->type == TOKEN_LPAREN ||
                     token->type == TOKEN_LBRACKET ||
                     token->type == TOKEN_TEMPLATE_START)) {
      *index = temp_index;
      break;
    }
    switch (token->type) {
    case TOKEN_CARET_ASSIGN:
    case TOKEN_STAR_ASSIGN:
    case TOKEN_SLASH_ASSIGN:
    case TOKEN_FLOORDIV_ASSIGN:
    case TOKEN_MODULO_ASSIGN:
    case TOKEN_MINUS_ASSIGN:
    case TOKEN_PLUS_ASSIGN:
    case TOKEN_ASSIGN:
      output = parse_assign(file, tokens, output.value, index);
      break;
    case TOKEN_LPAREN:
      output = parse_call(file, tokens, index, output.value);
      break;
    case TOKEN_DOT:
      output = parse_access(file, tokens, index, output.value);
      break;
    case TOKEN_TEMPLATE_START:
      output = parse_template(file, tokens, index, output.value);
      break;
    case TOKEN_QUESTION:
      if (process_operations) {
        output = parse_conditional_expression(file, tokens, index,
                                              output.value);
        break;
      }
      passed = true;
      break;
    case TOKEN_LBRACKET:
      output = parse_item_access(file, tokens, index, output.value);
      break;
      SWITCH_OPERATIONS
      if (process_operations) {
        output = parse_operations(file, tokens, index, output.value);
        break;
      }
      passed = true;
      break;
    default:
      *index = temp_index;
      passed = true;
    }
  }

  return output;
}

ParsedValueReturn parse_token(char *file, DArray *tokens, size_t *index,
                              bool inline_flag) {
  return parse_token_full(file, tokens, index, inline_flag, true);
}

ArErr parser(char *file, DArray *parsed, DArray *tokens, bool inline_flag) {
  size_t index = 0;
  bool expecting_new_line = false;
  while (index < tokens->size) {
    size_t old_index = index;
    ParsedValueReturn parsed_code =
        parse_token(file, tokens, &index, inline_flag);
    if (is_error(&parsed_code.err)) {
      return parsed_code.err;
    } else if (parsed_code.value) {
      if (expecting_new_line) {
        Token *token = darray_get(tokens, old_index);
        free_parsed(parsed_code.value);
        free(parsed_code.value);
        return path_specific_create_err(token->line, token->column,
                                        token->length, file, SyntaxError,
                                        "invalid syntax");
      }
      expecting_new_line = true;
      darray_push(parsed, parsed_code.value);
      free(parsed_code.value);
    } else {
      expecting_new_line = false;
    }
  }
  return no_err;
}

void free_parsed(ParsedValue *ptr) {

  if (!ptr) {
    fprintf(stderr, "panic: freeing NULL pointer\n");
    exit(EXIT_FAILURE);
  }
  ParsedValue *parsed = ptr;
  switch (parsed->type) {
  case AST_IDENTIFIER:
    free_identifier(parsed);
    break;
  case AST_CONDITIONAL_EXCEPTION:
    free_expression_conditional(parsed);
    break;
  case AST_NUMBER:
    mpq_clear(*(mpq_t *)parsed->data);
    free(parsed->data);
    break;
  case AST_STRING:
    free_parsed_string(parsed);
    break;
  case AST_RANGE:
    free_parse_range(parsed);
    break;
  case AST_ASSIGN:
    free_parse_assign(parsed);
    break;
  case AST_DECLARATION:
    free_declaration(parsed);
    break;
  case AST_CALL:
    free_parse_call(parsed);
    break;
  case AST_ACCESS:
    free_parse_access(parsed);
    break;
  case AST_ITEM_ACCESS:
    free_parse_item_access(parsed);
    break;
  case AST_NULL:
  case AST_BOOLEAN:
    break;
  case AST_IF:
    free_parsed_if(parsed);
    break;
  case AST_FOR:
    free_parsed_for(parsed);
    break;
  case AST_TRY:
    free_parsed_try(parsed);
    break;
  case AST_WITH:
    free_parsed_with(parsed);
    break;
  case AST_WHILE:
    free_parsed_while(parsed);
    break;
  case AST_OPERATION:
    free_operation(parsed);
    break;
  case AST_DOWRAP:
    free_dowrap(parsed);
    break;
  case AST_ARRAY:
    free_parsed_array(parsed);
    break;
  case AST_DICTIONARY:
    free_parsed_dictionary(parsed);
    break;
  case AST_FUNCTION:
    free_function(parsed);
    break;
  case AST_THROW:
    free_parsed_throw(parsed);
    break;
  case AST_RETURN:
    free_parsed_return(parsed);
    break;
  case AST_CONTINUE:
    free_parsed_continue(parsed);
    break;
  case AST_BREAK:
    free_parsed_break(parsed);
    break;
  case AST_DELETE:
    free_parsed_delete(parsed);
    break;
  case AST_TO_BOOL:
    free_not(parsed);
    break;
  case AST_NEGATION:
    free_negation(parsed);
    break;
  case AST_CLASS:
    free_class(parsed);
    break;
  case AST_IMPORT:
    free_import(parsed);
    break;
  case AST_TEMPLATE:
    free_parsed_template(parsed);
    break;
  }
}