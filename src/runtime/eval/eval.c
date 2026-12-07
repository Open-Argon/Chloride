/*
 * SPDX-FileCopyrightText: 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "eval.h"
#include "../../err.h"
#include "../../import.h"
#include "../objects/exceptions/exceptions.h"
#include "../objects/literals/literals.h"
#include "../runtime.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef MAX_C_STACK_LIMIT
#define MAX_C_STACK_LIMIT 64
#endif

// Works out which scope the code runs in:
//   omitted / null -> the caller's current scope, so the code sees and can
//                     change the caller's variables
//   dictionary     -> the dictionary is the global scope: variables are read
//                     from and written to it; builtins are still available
//   scope object   -> e.g. exception.frames[i].scope, to run code in the
//                     frame that threw
static Stack *resolve_scope(ArgonObject *arg, RuntimeState *state,
                            ArErr *err) {
  if (!arg || arg == ARGON_NULL) {
    if (state && state->currentStackFramePointer &&
        *state->currentStackFramePointer)
      return (*state->currentStackFramePointer)->stack;
    Stack *scope = create_scope(Global_Scope);
    scope->is_global = true;
    return scope;
  }
  if (arg->type == TYPE_SCOPE)
    return arg->value.as_scope;
  if (arg->type == TYPE_DICTIONARY) {
    Stack *scope = create_scope(Global_Scope);
    scope->scope = arg->value.as_hashmap;
    scope->is_global = true;
    return scope;
  }
  *err = create_err(TypeError,
                    "scope must be a dictionary, a scope object or null");
  return NULL;
}

static ArgonObject *run_source(const char *name, bool expression, size_t argc,
                               ArgonObject **argv, ArErr *err,
                               RuntimeState *state) {
  if (argc < 1 || argc > 2) {
    *err = create_err(TypeError,
                      "%s() takes a code string and an optional scope, got "
                      "%" PRIu64 " arguments",
                      name, (uint64_t)argc);
    return ARGON_NULL;
  }
  if (argv[0]->type != TYPE_STRING) {
    *err = create_err(TypeError, "%s() code must be a string", name);
    return ARGON_NULL;
  }
  Stack *scope = resolve_scope(argc == 2 ? argv[1] : NULL, state, err);
  if (!scope)
    return ARGON_NULL;

  uint16_t depth = state ? state->c_depth : 0;
  if (depth >= MAX_C_STACK_LIMIT) {
    *err = create_err(InternalError,
                      "C stack limit exceeded (too many nested eval/exec "
                      "calls)");
    return ARGON_NULL;
  }

  char path[16];
  snprintf(path, sizeof(path), "<%s>", name);

  struct string_struct *code = argv[0]->value.as_str;
  Translated translated =
      compile_argon_source(path, code->data, code->length, expression, err);
  if (is_error(err))
    return ARGON_NULL;

  RuntimeState run_state;
  init_runtime_state(&run_state, translated, translated.path);
  run_state.c_depth = depth + 1;
  runtime(translated, run_state, scope, err);
  if (is_error(err))
    return ARGON_NULL;

  if (expression && run_state.registers[0])
    return run_state.registers[0];
  return ARGON_NULL;
}

ARGON_FUNCTION(ARGON_eval,
               { return run_source("eval", true, argc, argv, err, state); })

ARGON_FUNCTION(ARGON_exec,
               { return run_source("exec", false, argc, argv, err, state); })

ARGON_FUNCTION(ARGON_exit, {
  int64_t code = 0;
  if (argc > 1) {
    *err = create_err(TypeError, "exit() takes at most 1 argument");
    return ARGON_NULL;
  }
  if (argc == 1) {
    if (!api->argon_is_i64(argv[0])) {
      *err = create_err(TypeError, "exit() code must be an integer");
      return ARGON_NULL;
    }
    code = api->argon_to_i64(argv[0], err);
    if (is_error(err))
      return ARGON_NULL;
  }
  // _Exit, not exit: exit() runs atexit handlers (the GC's among them) while
  // other threads may still be running, which can crash when exit() is
  // called from a thread. Flush buffered output first so nothing is lost.
  fflush(NULL);
  _Exit((int)code);
})
