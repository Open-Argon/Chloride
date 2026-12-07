/*
 * SPDX-FileCopyrightText: 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef FORMAT_H
#define FORMAT_H

#include "arobject.h"
#include <stddef.h>

#define FORMAT_DEFAULT_LINE_LENGTH 100

// Formats Argon source, splitting lines longer than line_length (0: never).
// Returns a malloc'd, NUL-terminated string (its length in *out_length), or
// NULL with *err set when the source has a syntax error or could not be
// formatted safely.
char *format_argon_source(char *path, const char *source, size_t length,
                          size_t line_length, size_t *out_length, ArErr *err);

#endif // FORMAT_H
