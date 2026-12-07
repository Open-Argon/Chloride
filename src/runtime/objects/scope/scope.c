/*
 * SPDX-FileCopyrightText: 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "scope.h"
#include "../../../err.h"
#include "../literals/literals.h"
#include "../../runtime.h"
#include "../dictionary/dictionary.h"
#include "../exceptions/exceptions.h"
#include "../string/string.h"

ArgonObject *ARGON_SCOPE_TYPE = NULL;

ArgonObject *create_scope_object(Stack *stack) {
  ArgonObject *object = new_instance(ARGON_SCOPE_TYPE, 0);
  object->type = TYPE_SCOPE;
  object->value.as_scope = stack;
  return object;
}

static Stack *get_scope(ArgonObject *object, ArErr *err) {
  if (object->type != TYPE_SCOPE) {
    *err = create_err(TypeError, "expected a scope object");
    return NULL;
  }
  return object->value.as_scope;
}

// Copy the variables of one scope into `out`, keeping any already present
// (an inner scope's variable shadows an outer one with the same name).
static void merge_scope(hashmap_GC *out, Stack *stack) {
  if (!stack->scope)
    return;
  size_t length;
  struct node_GC **nodes = hashmap_GC_to_array(stack->scope, &length);
  for (size_t i = 0; i < length; i++) {
    if (!hashmap_lookup_GC(out, nodes[i]->hash))
      hashmap_insert_GC(out, nodes[i]->hash, nodes[i]->key, nodes[i]->val,
                        0);
  }
}

// scope.locals() -> dictionary
// A snapshot of the variables local to the frame: every scope from the
// innermost one up to, but not including, the module (global) scope.
ARGON_METHOD(ARGON_SCOPE_TYPE, locals, {
  (void)state;
  (void)api;
  if (argc != 1) {
    *err = create_err(TypeError, "locals() takes no arguments");
    return ARGON_NULL;
  }
  Stack *stack = get_scope(argv[0], err);
  if (!stack)
    return ARGON_NULL;
  hashmap_GC *out = createHashmap_GC();
  for (Stack *s = stack; s && !s->is_global && s != Global_Scope; s = s->prev)
    merge_scope(out, s);
  return create_dictionary(out);
})

// scope.globals() -> dictionary
// The module (global) scope's variables. The dictionary is live: changing it
// changes the module's variables.
ARGON_METHOD(ARGON_SCOPE_TYPE, globals, {
  (void)state;
  (void)api;
  if (argc != 1) {
    *err = create_err(TypeError, "globals() takes no arguments");
    return ARGON_NULL;
  }
  Stack *stack = get_scope(argv[0], err);
  if (!stack)
    return ARGON_NULL;
  for (Stack *s = stack; s; s = s->prev) {
    if (s->is_global)
      return create_dictionary(init_scope(s)->scope);
  }
  return create_dictionary(createHashmap_GC());
})

ARGON_METHOD(ARGON_SCOPE_TYPE, __string__, {
  (void)state;
  (void)api;
  (void)argv;
  (void)argc;
  return new_string_object_null_terminated("<scope>");
})

void init_scope_type() {
  ARGON_SCOPE_TYPE = new_class();
  add_builtin_field(ARGON_SCOPE_TYPE, __name__,
                    new_string_object_null_terminated("scope"));
  add_builtin_field(ARGON_SCOPE_TYPE, __new__, NULL);
  MOUNT_ARGON_METHOD(ARGON_SCOPE_TYPE, locals)
  MOUNT_ARGON_METHOD(ARGON_SCOPE_TYPE, globals)
  MOUNT_ARGON_METHOD(ARGON_SCOPE_TYPE, __string__)
}
