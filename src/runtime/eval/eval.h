/*
 * SPDX-FileCopyrightText: 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef RUNTIME_EVAL_H
#define RUNTIME_EVAL_H
#include "../../arobject.h"
#include "../objects/object.h"

// eval(code, scope?) -> value of the expression `code`
// exec(code, scope?) -> null, runs the statements in `code`
// exit(code=0)       -> ends the process immediately
EXPOSE_ARGON_FUNCTION(ARGON_eval)
EXPOSE_ARGON_FUNCTION(ARGON_exec)
EXPOSE_ARGON_FUNCTION(ARGON_exit)

#endif // RUNTIME_EVAL_H
