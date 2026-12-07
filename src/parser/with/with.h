/*
 * SPDX-FileCopyrightText: 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef PARSE_WITH_H
#define PARSE_WITH_H
#include "../parser.h"

// with (value as name) body
//
// `with (a as x, b as y) body` is parsed as a `with` for `a` whose body is a
// `with` for `b`.
typedef struct {
  ParsedValue *value;
  char *name; // NULL without `as name`
  ParsedValue *body;
  int64_t line;
  int64_t column;
  int64_t length;
} ParsedWith;

ParsedValueReturn parse_with(char *file, DArray *tokens, size_t *index);

void free_parsed_with(void *ptr);

#endif // PARSE_WITH_H
