/*
 * SPDX-FileCopyrightText: 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "with.h"
#include "../../err.h"
#include "../../lexer/token.h"
#include "../../memory.h"
#include "../../runtime/objects/exceptions/exceptions.h"
#include "../../string/string.h"
#include <string.h>

struct with_item {
  ParsedValue *value;
  char *name;
  Token *token;
};

static void free_items(DArray *items) {
  for (size_t i = 0; i < items->size; i++) {
    struct with_item *item = darray_get(items, i);
    free_parsed(item->value);
    free(item->value);
    free(item->name);
  }
  darray_free(items, NULL);
}

static ParsedValueReturn fail(DArray *items, ArErr err) {
  free_items(items);
  return (ParsedValueReturn){err, NULL};
}

static ParsedValueReturn fail_at(DArray *items, char *file, Token *token,
                                 char *message) {
  return fail(items,
              path_specific_create_err(token->line, token->column,
                                       token->length, file, SyntaxError,
                                       message));
}

ParsedValueReturn parse_with(char *file, DArray *tokens, size_t *index) {
  (*index)++;

  DArray items;
  darray_init(&items, sizeof(struct with_item));

  ArErr err = error_if_finished(file, tokens, index);
  if (is_error(&err))
    return fail(&items, err);
  Token *token = darray_get(tokens, *index);
  if (token->type != TOKEN_LPAREN)
    return fail_at(&items, file, token, "expected '(' after with");
  (*index)++;

  for (;;) {
    skip_newlines_and_indents(tokens, index);
    err = error_if_finished(file, tokens, index);
    if (is_error(&err))
      return fail(&items, err);

    struct with_item item = {NULL, NULL, darray_get(tokens, *index)};
    ParsedValueReturn value = parse_token(file, tokens, index, true);
    if (is_error(&value.err))
      return fail(&items, value.err);
    if (!value.value)
      return fail_at(&items, file, item.token, "expected a value");
    item.value = value.value;
    darray_push(&items, &item);

    skip_newlines_and_indents(tokens, index);
    err = error_if_finished(file, tokens, index);
    if (is_error(&err))
      return fail(&items, err);
    token = darray_get(tokens, *index);

    if (token->type == TOKEN_AS) {
      (*index)++;
      skip_newlines_and_indents(tokens, index);
      err = error_if_finished(file, tokens, index);
      if (is_error(&err))
        return fail(&items, err);
      token = darray_get(tokens, *index);
      if (token->type != TOKEN_IDENTIFIER)
        return fail_at(&items, file, token, "expected identifier");
      ((struct with_item *)darray_get(&items, items.size - 1))->name =
          cloneString(token->value);
      (*index)++;
      skip_newlines_and_indents(tokens, index);
      err = error_if_finished(file, tokens, index);
      if (is_error(&err))
        return fail(&items, err);
      token = darray_get(tokens, *index);
    }

    if (token->type == TOKEN_COMMA) {
      (*index)++;
      skip_newlines_and_indents(tokens, index);
      err = error_if_finished(file, tokens, index);
      if (is_error(&err))
        return fail(&items, err);
      token = darray_get(tokens, *index);
      if (token->type == TOKEN_RPAREN)
        break; // trailing comma
      continue;
    }
    if (token->type != TOKEN_RPAREN)
      return fail_at(&items, file, token, "expected ',' or ')'");
    break;
  }
  (*index)++; // ')'

  skip_newlines_and_indents(tokens, index);
  err = error_if_finished(file, tokens, index);
  if (is_error(&err))
    return fail(&items, err);

  Token *body_token = darray_get(tokens, *index);
  ParsedValueReturn body = parse_token(file, tokens, index, false);
  if (is_error(&body.err))
    return fail(&items, body.err);
  if (!body.value)
    return fail_at(&items, file, body_token, "expected body");

  // innermost first: the last item's `with` holds the body
  ParsedValue *result = body.value;
  for (size_t i = items.size; i-- > 0;) {
    struct with_item *item = darray_get(&items, i);
    ParsedWith *with = checked_malloc(sizeof(ParsedWith));
    with->value = item->value;
    with->name = item->name;
    with->body = result;
    with->line = item->token->line;
    with->column = item->token->column;
    with->length = item->token->length;
    result = checked_malloc(sizeof(ParsedValue));
    result->type = AST_WITH;
    result->data = with;
  }
  darray_free(&items, NULL);
  return (ParsedValueReturn){no_err, result};
}

void free_parsed_with(void *ptr) {
  ParsedValue *parsed = ptr;
  ParsedWith *with = parsed->data;
  free_parsed(with->value);
  free(with->value);
  free(with->name);
  free_parsed(with->body);
  free(with->body);
  free(with);
}
