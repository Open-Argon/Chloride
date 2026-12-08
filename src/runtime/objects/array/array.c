/*
 * SPDX-FileCopyrightText: 2025, 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "array.h"
#include "../../../../include/ArgonTypes.h"
#include "../../../err.h"
#include "../../../memory.h"
#include "../../call/call.h"
#include "../../internals/dynamic_array_armem/darray_armem.h"
#include "../exceptions/exceptions.h"
#include "../literals/literals.h"
#include "../number/number.h"
#include "../slice/slice.h"
#include "../string/string.h"
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

ArgonObject *ARRAY_TYPE;
ArgonObject *ARRAY_ITERATOR_TYPE;
ArgonObject *ARGON_ARRAY_CREATE;

ArgonObject *create_array(ArgonObject **argv, size_t argc) {
  ArgonObject *object = new_instance(ARRAY_TYPE, sizeof(darray_armem));
  object->type = TYPE_ARRAY;

  object->value.as_array = darray_armem_create();

  darray_armem_init(object->value.as_array, sizeof(ArgonObject *), argc);

  memcpy(object->value.as_array->data, argv, argc * sizeof(ArgonObject *));

  return object;
}

ARGON_FUNCTION(ARRAY_CREATE, { return create_array(argv, argc); })

ARGON_METHOD(ARRAY_TYPE, __new__, {
  if (argc != 2) {
    *err = create_err(RuntimeError, "__new__ expects 2 arguments, got %" PRIu64,
                      argc);
    return ARGON_NULL;
  }

  ArgonObject *iter_method = get_builtin_field_for_class(
      get_builtin_field(argv[1], __class__), __iter__, argv[1]);
  if (!iter_method)
    return api->throw_argon_error(err, RuntimeError,
                                  "Object doesn't have __iter__ method");
  ArgonObject *iter_obj = argon_call(iter_method, 0, NULL, NULL, err, state);

  ArgonObject *next_method = get_builtin_field_for_class(
      get_builtin_field(iter_obj, __class__), __next__, iter_obj);
  if (!next_method)
    return api->throw_argon_error(
        err, RuntimeError, "Iterator object doesn't have __next__ method");

  ArgonObject *object = new_instance(ARRAY_TYPE, sizeof(darray_armem));
  object->type = TYPE_ARRAY;
  object->value.as_array = darray_armem_create();
  darray_armem_init(object->value.as_array, sizeof(ArgonObject *), 0);

  while (true) {
    ArgonObject *item = argon_call(next_method, 0, NULL, NULL, err, state);
    if (err->ptr == StopIteration_instance) {
      err->ptr = ARGON_NULL;
      break;
    } else if (api->is_error(err)) {
      return ARGON_NULL;
    }
    darray_armem_insert(object->value.as_array, object->value.as_array->size,
                        &item);
  }

  return object;
})

ARGON_METHOD(ARRAY_TYPE, __string__, {
  if (argc != 1) {
    *err = create_err(RuntimeError,
                      "__string__ expects 1 argument, got %" PRIu64, argc);
    return ARGON_NULL;
  }

  if (!is_being_repr)
    is_being_repr = createHashmap();

  if (hashmap_lookup(is_being_repr, (uint64_t)argv[0]))
    return new_string_object_null_terminated("[...]");

  hashmap_insert(is_being_repr, (uint64_t)argv[0], NULL, (void *)true, 0);

  darray_armem *array = argv[0]->value.as_array;

  size_t capacity = 32;
  char *string = checked_malloc(capacity);
  size_t string_length = 1;
  string[0] = '[';

  for (size_t i = 0; i < array->size; i++) {
    ArgonObject *item = *(ArgonObject **)darray_armem_get(array, i);
    ArgonObject *string_convert_method = get_builtin_field_for_class(
        get_builtin_field(item, __class__), __repr__, item);

    if (i) {
      char *string_obj = ", ";
      size_t length = strlen(string_obj);
      bool resized = false;
      while (capacity < string_length + length) {
        capacity *= 2;
        resized = true;
      }
      if (resized)
        string = realloc(string, capacity);
      memcpy(string + string_length, string_obj, length);
      string_length += length;
    }

    if (string_convert_method) {
      ArgonObject *string_object =
          argon_call(string_convert_method, 0, NULL, NULL, err, state);
      bool resized = false;
      while (capacity < string_length + string_object->value.as_str->length) {
        capacity *= 2;
        resized = true;
      }
      if (resized)
        string = realloc(string, capacity);
      memcpy(string + string_length, string_object->value.as_str->data,
             string_object->value.as_str->length);
      string_length += string_object->value.as_str->length;
    } else {
      char *string_obj = "<object>";
      size_t length = strlen(string_obj);
      bool resized = false;
      while (capacity < string_length + length) {
        capacity *= 2;
        resized = true;
      }
      if (resized)
        string = realloc(string, capacity);
      memcpy(string + string_length, string_obj, length);
      string_length += length;
    }
  }
  if (capacity < string_length + 1) {
    capacity += 1;
    string = realloc(string, capacity);
  }
  string[string_length] = ']';
  string_length += 1;

  ArgonObject *result = new_string_object(string, string_length, 0);

  free(string);
  hashmap_remove(is_being_repr, (uint64_t)argv[0]);
  if (!is_being_repr->count)
    hashmap_free(is_being_repr, NULL);
  return result;
})

ARGON_METHOD(ARRAY_TYPE, append, {
  if (argc < 1) {
    *err = create_err(RuntimeError,
                      "append expects at least 1 argument, got %" PRIu64, argc);
    return ARGON_NULL;
  }
  GET_SELF(TYPE_ARRAY);
  if (argc == 1)
    return self;
  size_t start = self->value.as_array->size;
  darray_armem_resize(self->value.as_array, start + argc - 1);
  memcpy(self->value.as_array->data + (start * sizeof(ArgonObject *)), argv + 1,
         (argc - 1) * sizeof(ArgonObject *));
  return self;
})

ARGON_METHOD(ARRAY_TYPE, of_size, {
  if (argc != 1) {
    *err = create_err(RuntimeError, "of_size expects 1 argument, got %" PRIu64,
                      argc);
    return ARGON_NULL;
  }
  int64_t size = api->argon_to_i64(argv[0], err);
  if (api->is_error(err))
    return ARGON_NULL;
  ArgonObject *object = new_instance(ARRAY_TYPE, sizeof(darray_armem));
  object->type = TYPE_ARRAY;

  object->value.as_array = darray_armem_create();

  darray_armem_init(object->value.as_array, sizeof(ArgonObject *), size);

  for (int64_t i = 0; i < size; i++) {
    ((ArgonObject **)object->value.as_array->data)[i] = ARGON_NULL;
  }

  return object;
})

// The __equal__ method used to compare `value` with array items, or NULL with
// err set if it has none.
static ArgonObject *equality_method(ArgonObject *value, ArErr *err) {
  ArgonObject *object_class = get_builtin_field(value, __class__);
  ArgonObject *object__equal__ =
      get_builtin_field_for_class(object_class, __equal__, value);
  if (!object__equal__) {
    ArgonObject *cls___name__ = get_builtin_field(object_class, __name__);
    *err = create_err(RuntimeError,
                      "Object of type '%.*s' is missing __equal__ method",
                      (int)cls___name__->value.as_str->length,
                      cls___name__->value.as_str->data);
  }
  return object__equal__;
}

// Searches arr[start], arr[start + step], ... while in bounds for an item
// equal to the value `equal` belongs to. Returns its index, -1 if there is
// none, or -2 if comparing threw.
static int64_t find_in_array(darray_armem *arr, ArgonObject *equal,
                             int64_t start, int64_t step, ArErr *err,
                             RuntimeState *state) {
  for (int64_t i = start; i >= 0 && i < (int64_t)arr->size; i += step) {
    ArgonObject *result = argon_call(
        equal, 1,
        (ArgonObject *[]){*(ArgonObject **)darray_armem_get(arr, (size_t)i)},
        NULL, err, state);
    if (is_error(err))
      return -2;
    if (result == ARGON_TRUE)
      return i;
  }
  return -1;
}

ARGON_METHOD(ARRAY_TYPE, __contains__, {
  if (argc != 2) {
    *err = create_err(RuntimeError,
                      "__contains__ expects 2 arguments, got %" PRIu64, argc);
    return ARGON_NULL;
  }
  ArgonObject *equal = equality_method(argv[1], err);
  if (!equal)
    return ARGON_NULL;
  int64_t found =
      find_in_array(argv[0]->value.as_array, equal, 0, 1, err, state);
  if (found == -2)
    return ARGON_NULL;
  return found >= 0 ? ARGON_TRUE : ARGON_FALSE;
})

// index_of(value, from = 0): the index of the first item equal to value at or
// after `from`, or -1. A negative `from` counts from the end, like strings.
ARGON_METHOD(ARRAY_TYPE, index_of, {
  if (argc != 2 && argc != 3) {
    *err = create_err(RuntimeError,
                      "index_of expects 2 or 3 arguments, got %" PRIu64, argc);
    return ARGON_NULL;
  }
  darray_armem *arr = argv[0]->value.as_array;
  int64_t from = 0;
  if (argc == 3) {
    from = api->argon_to_i64(argv[2], err);
    if (api->is_error(err))
      return ARGON_NULL;
    if (from < 0)
      from += (int64_t)arr->size;
    if (from < 0)
      from = 0;
  }
  ArgonObject *equal = equality_method(argv[1], err);
  if (!equal)
    return ARGON_NULL;
  int64_t found = find_in_array(arr, equal, from, 1, err, state);
  if (found == -2)
    return ARGON_NULL;
  return new_number_object_from_int64(found);
})

// last_index_of(value, from = length - 1): the index of the last item equal
// to value at or before `from`, or -1. A negative `from` counts from the end.
ARGON_METHOD(ARRAY_TYPE, last_index_of, {
  if (argc != 2 && argc != 3) {
    *err = create_err(RuntimeError,
                      "last_index_of expects 2 or 3 arguments, got %" PRIu64,
                      argc);
    return ARGON_NULL;
  }
  darray_armem *arr = argv[0]->value.as_array;
  int64_t from = (int64_t)arr->size - 1;
  if (argc == 3) {
    from = api->argon_to_i64(argv[2], err);
    if (api->is_error(err))
      return ARGON_NULL;
    if (from < 0)
      from += (int64_t)arr->size;
    if (from > (int64_t)arr->size - 1)
      from = (int64_t)arr->size - 1;
  }
  ArgonObject *equal = equality_method(argv[1], err);
  if (!equal)
    return ARGON_NULL;
  int64_t found = find_in_array(arr, equal, from, -1, err, state);
  if (found == -2)
    return ARGON_NULL;
  return new_number_object_from_int64(found);
})

ARGON_METHOD(ARRAY_TYPE, get_length, {
  if (argc != 1) {
    *err = create_err(RuntimeError,
                      "get_length expects 1 argument, got %" PRIu64, argc);
    return ARGON_NULL;
  }
  return new_number_object_from_int64(argv[0]->value.as_array->size);
})

ARGON_METHOD(ARRAY_TYPE, set_length, {
  if (argc != 2) {
    *err = create_err(RuntimeError,
                      "set_length expects 2 arguments, got %" PRIu64, argc);
    return ARGON_NULL;
  }

  *err = create_err(RuntimeError, "attribute 'length' is immutable");
  return ARGON_NULL;
})

ARGON_METHOD(ARRAY_TYPE, join, {
  if (argc != 2) {
    *err = create_err(RuntimeError, "join expects 2 arguments, got %" PRIu64,
                      argc);
    return ARGON_NULL;
  }
  struct string join = api->argon_to_string(argv[1], err);

  size_t length = 0;

  for (size_t i = 0; i < argv[0]->value.as_array->size; i++) {
    ArgonObject *item =
        *(ArgonObject **)darray_armem_get(argv[0]->value.as_array, i);
    if (item->type != TYPE_STRING) {
      return api->throw_argon_error(err, ValueError,
                                    "index %" PRId64 " contains non string", i);
    }
    length += item->value.as_str->length;
    if (i != argv[0]->value.as_array->size - 1)
      length += join.length;
  }

  char *data = checked_malloc(length);
  char *p = data;

  for (size_t i = 0; i < argv[0]->value.as_array->size; i++) {
    ArgonObject *item =
        *(ArgonObject **)darray_armem_get(argv[0]->value.as_array, i);
    memcpy(p, item->value.as_str->data, item->value.as_str->length);
    p += item->value.as_str->length;
    if (i != argv[0]->value.as_array->size - 1) {
      memcpy(p, join.data, join.length);
      p += join.length;
    }
  }

  ArgonObject *result = api->string_to_argon((struct string){data, length});
  free(data);
  return result;
})

ARGON_METHOD(ARRAY_TYPE, insert, {
  if (argc < 2) {
    *err =
        create_err(RuntimeError,
                   "insert expects at least 2 arguments, got %" PRIu64, argc);
    return ARGON_NULL;
  }
  GET_SELF(TYPE_ARRAY);
  int64_t pos = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return ARGON_NULL;
  if (pos > (int64_t)self->value.as_array->size && 0 < pos)
    return self;
  if (argc == 2)
    return self;
  size_t size = argc - 2;
  size_t move_size = self->value.as_array->size - pos;
  size_t old_size = self->value.as_array->size;
  darray_armem_resize(self->value.as_array, old_size + size);
  ArgonObject **data = self->value.as_array->data;
  memmove(data + pos + size, data + pos, move_size * sizeof(ArgonObject *));
  memcpy(data + pos, argv + 2, size * sizeof(ArgonObject *));
  return self;
})

ARGON_METHOD(ARRAY_TYPE, pop, {
  if (argc > 2 || argc < 1) {
    *err = create_err(RuntimeError,
                      "pop expects 1 or 2 arguments, got %" PRIu64, argc);
    return ARGON_NULL;
  }
  size_t pos = UINT64_MAX;
  if (argc == 2)
    pos = api->argon_to_i64(argv[1], err);
  darray_armem *arr = argv[0]->value.as_array;
  if (api->is_error(err))
    return ARGON_NULL;
  ArgonObject *out;
  if (!darray_armem_pop(arr, pos, &out))
    return api->throw_argon_error(err, IndexError, "pop from empty array");
  return out;
})

ARGON_METHOD(ARRAY_TYPE, __getitem__, {
  if (argc != 2) {
    *err = create_err(RuntimeError,
                      "__getitem__ expects 2 arguments, got %" PRIu64, argc);
    return ARGON_NULL;
  }
  darray_armem *arr = argv[0]->value.as_array;
  if (argv[1]->type == TYPE_SLICE) { // slice

    SliceIndices indices;
    if (slice_indices(argv[1], arr->size, &indices, err, api) != 0)
      return ARGON_NULL;

    ArgonObject *slice = new_instance(ARRAY_TYPE, sizeof(darray_armem));
    slice->type = TYPE_ARRAY;

    slice->value.as_array = darray_armem_create();

    int64_t size = 0;
    if (indices.step > 0 && indices.stop > indices.start)
      size = (indices.stop - indices.start + indices.step - 1) / indices.step;
    else if (indices.step < 0 && indices.stop < indices.start)
      size =
          (indices.start - indices.stop - indices.step - 1) / (-indices.step);

    darray_armem_init(slice->value.as_array, sizeof(ArgonObject *), size);

    for (int64_t i = 0; i < size; i++) {
      int64_t src_index =
          indices.start + i * indices.step; // source index follows step
      ((ArgonObject **)slice->value.as_array->data)[i] =
          *(ArgonObject **)darray_armem_get(arr, src_index);
    }

    return slice;
  }
  int64_t index = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return ARGON_NULL;
  if (index < 0)
    index += arr->size;
  if (index >= (int64_t)arr->size || index < 0) {
    return api->throw_argon_error(err, IndexError, "index out of range");
  }
  return *(ArgonObject **)darray_armem_get(arr, index);
})

ARGON_METHOD(ARRAY_TYPE, __setitem__, {
  darray_armem *arr = argv[0]->value.as_array;
  if (argc != 3) {
    *err = create_err(RuntimeError,
                      "__setitem__ expects 3 arguments, got %" PRIu64, argc);
    return ARGON_NULL;
  }
  if (argv[1]->type == TYPE_SLICE) {
    SliceIndices indices;
    if (slice_indices(argv[1], arr->size, &indices, err, api) != 0)
      return ARGON_NULL;

    int64_t slice_len = 0;
    if (indices.step > 0 && indices.stop > indices.start)
      slice_len =
          (indices.stop - indices.start + indices.step - 1) / indices.step;
    else if (indices.step < 0 && indices.stop < indices.start)
      slice_len =
          (indices.start - indices.stop - indices.step - 1) / (-indices.step);

    // Collect new values from the iterable (argv[2])
    ArgonObject *iter_method = get_builtin_field_for_class(
        get_builtin_field(argv[2], __class__), __iter__, argv[2]);
    if (!iter_method)
      return api->throw_argon_error(err, RuntimeError,
                                    "Object doesn't have __iter__ method");
    ArgonObject *iter_obj = argon_call(iter_method, 0, NULL, NULL, err, state);
    if (api->is_error(err))
      return ARGON_NULL;

    ArgonObject *next_method = get_builtin_field_for_class(
        get_builtin_field(iter_obj, __class__), __next__, iter_obj);
    if (!next_method)
      return api->throw_argon_error(
          err, RuntimeError, "Iterator object doesn't have __next__ method");

    // Collect all new items into a temporary buffer
    darray_armem *new_items = darray_armem_create();
    darray_armem_init(new_items, sizeof(ArgonObject *), 0);

    while (true) {
      ArgonObject *item = argon_call(next_method, 0, NULL, NULL, err, state);
      if (err->ptr == StopIteration_instance) {
        err->ptr = ARGON_NULL;
        break;
      } else if (api->is_error(err)) {
        return ARGON_NULL;
      }
      darray_armem_insert(new_items, new_items->size, &item);
    }

    int64_t new_len = (int64_t)new_items->size;

    if (indices.step != 1) {
      // Extended slice: new iterable must match the slice length exactly
      if (new_len != slice_len) {
        return api->throw_argon_error(
            err, ValueError,
            "attempt to assign sequence of size %" PRId64
            " to extended slice of size %" PRId64,
            new_len, slice_len);
      }
      for (int64_t i = 0; i < slice_len; i++) {
        int64_t dst = indices.start + i * indices.step;
        ArgonObject *val = *(ArgonObject **)darray_armem_get(new_items, i);
        *(ArgonObject **)darray_armem_get(arr, dst) = val;
      }
    } else {
      // Simple slice (step == 1 or step == -1):
      // Normalize so we always work left-to-right with step == 1
      int64_t start = indices.start;
      if (indices.step == -1) {
        // reverse the new_items to match assignment order
        for (int64_t lo = 0, hi = new_len - 1; lo < hi; lo++, hi--) {
          ArgonObject **a = (ArgonObject **)darray_armem_get(new_items, lo);
          ArgonObject **b = (ArgonObject **)darray_armem_get(new_items, hi);
          ArgonObject *tmp = *a;
          *a = *b;
          *b = tmp;
        }
        // recalculate start for step==-1 slices: the affected region is
        // [stop+1 .. start] inclusive, left-to-right
        start = indices.stop + 1;
      }

      int64_t del_count = slice_len; // elements being removed
      int64_t old_size = (int64_t)arr->size;
      int64_t new_size = old_size - del_count + new_len;

      if (new_len < del_count) {
        // Shrink: shift tail left
        int64_t shift = del_count - new_len;
        for (int64_t i = start + new_len; i < new_size; i++) {
          *(ArgonObject **)darray_armem_get(arr, i) =
              *(ArgonObject **)darray_armem_get(arr, i + shift);
        }
        // Trim the array
        arr->size = (size_t)new_size;
      } else if (new_len > del_count) {
        // Grow: insert extra slots by shifting tail right
        int64_t shift = new_len - del_count;
        // Expand backing storage
        for (int64_t i = 0; i < shift; i++)
          darray_armem_insert(arr, arr->size, &ARGON_NULL);
        // Shift existing tail to the right
        for (int64_t i = new_size - 1; i >= start + new_len; i--) {
          *(ArgonObject **)darray_armem_get(arr, i) =
              *(ArgonObject **)darray_armem_get(arr, i - shift);
        }
      }

      // Write new values into [start .. start+new_len)
      for (int64_t i = 0; i < new_len; i++) {
        ArgonObject *val = *(ArgonObject **)darray_armem_get(new_items, i);
        *(ArgonObject **)darray_armem_get(arr, start + i) = val;
      }
    }

    return argv[2];
  }

  // --- integer index ---
  int64_t index = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return ARGON_NULL;
  if (index < 0)
    index += arr->size;
  if (index >= (int64_t)arr->size || index < 0)
    return api->throw_argon_error(err, IndexError, "index out of range");

  *(ArgonObject **)darray_armem_get(arr, index) = argv[2];
  return argv[2];
})

ARGON_METHOD(ARRAY_TYPE, map, {
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;
  GET_SELF(TYPE_ARRAY)

  ArgonObject *object = new_instance(ARRAY_TYPE, sizeof(darray_armem));
  object->type = TYPE_ARRAY;

  object->value.as_array = darray_armem_create();

  darray_armem_init(object->value.as_array, sizeof(ArgonObject *),
                    self->value.as_array->size);

  for (size_t i = 0; i < object->value.as_array->size; i++) {
    *(ArgonObject **)darray_armem_get(object->value.as_array, i) = api->call(
        argv[1], 1, (ArgonObject **)darray_armem_get(self->value.as_array, i),
        NULL, err, state);
    if (api->is_error(err))
      return api->ARGON_NULL;
  }

  return object;
})

ARGON_METHOD(ARRAY_TYPE, filter, {
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;
  GET_SELF(TYPE_ARRAY)

  ArgonObject *object = new_instance(ARRAY_TYPE, sizeof(darray_armem));
  object->type = TYPE_ARRAY;

  object->value.as_array = darray_armem_create();

  darray_armem_init(object->value.as_array, sizeof(ArgonObject *), 0);

  for (size_t i = 0; i < self->value.as_array->size; i++) {
    ArgonObject **item =
        (ArgonObject **)darray_armem_get(self->value.as_array, i);
    ArgonObject *value = api->call(argv[1], 1, item, NULL, err, state);
    if (api->is_error(err))
      return api->ARGON_NULL;

    bool truthiness;

    if (value == ARGON_TRUE)
      truthiness = true;
    else if (value == ARGON_FALSE)
      truthiness = false;
    else if ((value->type != TYPE_OBJECT)) {
      truthiness = value->as_bool;
    } else {
      ArgonObject *args[] = {ARGON_BOOL_TYPE, value};
      truthiness = ARGON_FUNC_ARGON_BOOL_TYPE___new__(2, args, NULL, err, state,
                                                      NULL) == ARGON_TRUE;
      if (api->is_error(err))
        return api->ARGON_NULL;
    }

    if (truthiness) {
      darray_armem_insert(object->value.as_array, -1, item);
    }
  }

  return object;
})

static int argon_array_compare(ArgonObject **a, ArgonObject **b,
                               ArgonObject *callback, ArgonNativeAPI *api,
                               ArErr *err, void *state) {
  ArgonObject *args[] = {*a, *b};
  ArgonObject *result = api->call(callback, 2, args, NULL, err, state);
  if (api->is_error(err))
    return 0;

  // Expect the callback to return a number (like JS: negative, 0, positive)
  // Adjust this depending on how your numeric type works
  if (result->type == TYPE_NUMBER) {
    int64_t result_i64 = api->argon_to_i64(result, err);
    return (result_i64 < 0) ? -1 : (result_i64 > 0) ? 1 : 0;
  }

  return 0;
}
static void argon_insertion_sort(ArgonObject **arr, size_t lo, size_t hi,
                                 ArgonObject *callback, ArgonNativeAPI *api,
                                 ArErr *err, void *state) {
  for (size_t i = lo + 1; i <= hi; i++) {
    ArgonObject *key = arr[i];
    size_t j = i;
    while (j > lo && argon_array_compare(&arr[j - 1], &key, callback, api, err,
                                         state) > 0) {
      if (api->is_error(err))
        return;
      arr[j] = arr[j - 1];
      j--;
    }
    arr[j] = key;
  }
}

static void argon_qsort(ArgonObject **arr, size_t lo, size_t hi,
                        ArgonObject *callback, ArgonNativeAPI *api, ArErr *err,
                        void *state) {
  if (api->is_error(err))
    return;

  // Use insertion sort for small subarrays — also sidesteps the n<3 edge case
  if (hi - lo < 16) {
    argon_insertion_sort(arr, lo, hi, callback, api, err, state);
    return;
  }

  // Median-of-three is now safe since we have at least 16 elements
  size_t mid = lo + (hi - lo) / 2;
  if (argon_array_compare(&arr[lo], &arr[mid], callback, api, err, state) > 0) {
    ArgonObject *tmp = arr[lo];
    arr[lo] = arr[mid];
    arr[mid] = tmp;
  }
  if (argon_array_compare(&arr[lo], &arr[hi], callback, api, err, state) > 0) {
    ArgonObject *tmp = arr[lo];
    arr[lo] = arr[hi];
    arr[hi] = tmp;
  }
  if (argon_array_compare(&arr[mid], &arr[hi], callback, api, err, state) > 0) {
    ArgonObject *tmp = arr[mid];
    arr[mid] = arr[hi];
    arr[hi] = tmp;
  }

  if (api->is_error(err))
    return;

  // Place pivot at hi-1 (safe: hi >= lo+16, so hi-1 > mid > lo)
  ArgonObject *pivot = arr[mid];
  {
    ArgonObject *tmp = arr[mid];
    arr[mid] = arr[hi - 1];
    arr[hi - 1] = tmp;
  }

  size_t i = lo;     // will be pre-incremented before first compare
  size_t j = hi - 1; // will be pre-decremented before first compare

  for (;;) {
    while (argon_array_compare(&arr[++i], &pivot, callback, api, err, state) <
               0 &&
           !api->is_error(err))
      ;
    while (j > lo &&
           argon_array_compare(&pivot, &arr[--j], callback, api, err, state) <
               0 &&
           !api->is_error(err))
      ;
    if (api->is_error(err) || i >= j)
      break;
    ArgonObject *tmp = arr[i];
    arr[i] = arr[j];
    arr[j] = tmp;
  }

  // Restore pivot to its final position
  {
    ArgonObject *tmp = arr[i];
    arr[i] = arr[hi - 1];
    arr[hi - 1] = tmp;
  }

  if (!api->is_error(err)) {
    if (i > 0 && i - 1 > lo)
      argon_qsort(arr, lo, i - 1, callback, api, err, state);
    if (i + 1 < hi)
      argon_qsort(arr, i + 1, hi, callback, api, err, state);
  }
}

ARGON_METHOD(ARRAY_TYPE, sort, {
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;
  GET_SELF(TYPE_ARRAY)

  size_t n = self->value.as_array->size;
  if (n <= 1)
    return self; // nothing to do

  // Build a flat C array of pointers for easy swapping
  ArgonObject **arr = malloc(n * sizeof(ArgonObject *));
  if (!arr) {
    // set OOM error via your api if you have that
    return api->ARGON_NULL;
  }

  memcpy(arr, self->value.as_array->data, n * sizeof(ArgonObject *));
  for (size_t i = 0; i < n; i++)
    arr[i] = *(ArgonObject **)darray_armem_get(self->value.as_array, i);

  argon_qsort(arr, 0, n - 1, argv[1], api, err, state);

  if (api->is_error(err)) {
    free(arr);
    return api->ARGON_NULL;
  }

  // Write sorted pointers back — sort in place like JS Array.prototype.sort
  memcpy(self->value.as_array->data, arr, n * sizeof(ArgonObject *));
  for (size_t i = 0; i < n; i++)
    *(ArgonObject **)darray_armem_get(self->value.as_array, i) = arr[i];

  free(arr);
  return self; // JS sort mutates and returns self
})

ARGON_METHOD(ARRAY_TYPE, __delitem__, {
  if (argc != 2) {
    *err = create_err(RuntimeError,
                      "__delitem__ expects 2 arguments, got %" PRIu64, argc);
    return ARGON_NULL;
  }

  darray_armem *arr = argv[0]->value.as_array;

  if (argv[1]->type == TYPE_SLICE) {
    SliceIndices indices;
    if (slice_indices(argv[1], arr->size, &indices, err, api) != 0)
      return ARGON_NULL;

    int64_t slice_len = 0;
    if (indices.step > 0 && indices.stop > indices.start)
      slice_len =
          (indices.stop - indices.start + indices.step - 1) / indices.step;
    else if (indices.step < 0 && indices.stop < indices.start)
      slice_len =
          (indices.start - indices.stop - indices.step - 1) / (-indices.step);

    if (slice_len == 0)
      return ARGON_NULL;

    if (indices.step == 1 || indices.step == -1) {
      // Simple slice: contiguous region to remove
      int64_t start = (indices.step == 1) ? indices.start : indices.stop + 1;
      int64_t old_size = (int64_t)arr->size;
      int64_t new_size = old_size - slice_len;

      // Shift tail left over the deleted region
      for (int64_t i = start; i < new_size; i++)
        *(ArgonObject **)darray_armem_get(arr, i) =
            *(ArgonObject **)darray_armem_get(arr, i + slice_len);

      arr->size = (size_t)new_size;
    } else {
      // Extended slice: delete indices individually.
      // Collect the indices to delete, then compact in one pass.
      // Mark slots as NULL first, then squeeze them out.
      for (int64_t i = 0; i < slice_len; i++) {
        int64_t idx = indices.start + i * indices.step;
        *(ArgonObject **)darray_armem_get(arr, idx) = NULL;
      }

      int64_t write = 0;
      for (int64_t read = 0; read < (int64_t)arr->size; read++) {
        ArgonObject *slot = *(ArgonObject **)darray_armem_get(arr, read);
        if (slot != NULL)
          *(ArgonObject **)darray_armem_get(arr, write++) = slot;
      }
      arr->size = (size_t)write;
    }

    return ARGON_NULL;
  }

  // --- integer index ---
  int64_t index = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return ARGON_NULL;
  if (index < 0)
    index += arr->size;
  if (index >= (int64_t)arr->size || index < 0)
    return api->throw_argon_error(err, IndexError, "index out of range");

  // Shift everything after the deleted index one slot left
  for (int64_t i = index; i < (int64_t)arr->size - 1; i++)
    *(ArgonObject **)darray_armem_get(arr, i) =
        *(ArgonObject **)darray_armem_get(arr, i + 1);

  arr->size--;
  return ARGON_NULL;
})

ARGON_METHOD(ARRAY_TYPE, __iter__, {
  if (argc != 1) {
    *err = create_err(RuntimeError, "__iter__ expects 1 argument, got %" PRIu64,
                      argc);
    return ARGON_NULL;
  }
  ArgonObject *self = argv[0];
  ArgonObject *iterator =
      new_instance(ARRAY_ITERATOR_TYPE, sizeof(struct as_array_iterator));
  iterator->type = TYPE_ARRAY_ITERATOR;
  iterator->value.as_array_iterator =
      (struct as_array_iterator *)((char *)iterator + sizeof(ArgonObject));
  iterator->value.as_array_iterator->current = 0;
  iterator->value.as_array_iterator->array = self->value.as_array;
  return iterator;
})

ARGON_METHOD(ARRAY_ITERATOR_TYPE, __next__, {
  if (argc != 1) {
    *err = create_err(RuntimeError, "__next__ expects 1 argument, got %" PRIu64,
                      argc);
    return ARGON_NULL;
  }
  ArgonObject *self = argv[0];
  struct as_array_iterator *array_iterator = self->value.as_array_iterator;

  if (array_iterator->current >= array_iterator->array->size) {
    err->ptr = StopIteration_instance;
    return ARGON_NULL;
  }

  ArgonObject *value = *(ArgonObject **)darray_armem_get(
      array_iterator->array, array_iterator->current++);

  return value;
})

void init_array_type() {
  ARRAY_TYPE = new_class();
  add_builtin_field(ARRAY_TYPE, __name__,
                    new_string_object_null_terminated("array"));
  MOUNT_ARGON_METHOD(ARRAY_TYPE, __new__)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, __string__)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, append)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, insert)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, pop)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, get_length)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, set_length)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, join)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, map)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, filter)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, sort)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, __getitem__)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, __setitem__)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, __delitem__)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, __contains__)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, index_of)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, last_index_of)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, __iter__)
  MOUNT_ARGON_METHOD(ARRAY_TYPE, of_size)

  ARRAY_ITERATOR_TYPE = new_class();
  add_builtin_field(ARRAY_ITERATOR_TYPE, __next__,
                    create_argon_native_function(
                        "__next__", ARGON_FUNC_ARRAY_ITERATOR_TYPE___next__));

  ARGON_ARRAY_CREATE =
      create_argon_native_function("ARRAY_CREATE", ARGON_FUNC_ARRAY_CREATE);
}