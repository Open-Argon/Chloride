/*
 * SPDX-FileCopyrightText: 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef RUNTIME_SCOPE_H
#define RUNTIME_SCOPE_H
#include "../../../arobject.h"
#include "../object.h"

// A `scope` object is a handle on a chain of variable scopes, e.g. the
// variables visible at the point a stack frame threw an exception. It can be
// passed to eval/exec to run code there, and inspected with locals() and
// globals().
extern ArgonObject *ARGON_SCOPE_TYPE;

void init_scope_type();

ArgonObject *create_scope_object(Stack *stack);

#endif // RUNTIME_SCOPE_H
