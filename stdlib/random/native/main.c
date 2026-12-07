// SPDX-FileCopyrightText: 2025, 2026 William Bell
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "Argon.h"
#include "random.h"
#include <inttypes.h>

#define OS_RNG_ERROR "failed to read from the operating system's secure random number generator"

/* Fetch and validate a PCG state buffer created by random_seed. */
static Random *get_state(ArgonNativeAPI *api, ArgonObject *obj,
                         ArgonError *err) {
  struct buffer b = api->argon_buffer_to_buffer(obj, err);
  if (api->is_error(err))
    return NULL;
  if (b.size != sizeof(Random)) {
    api->throw_argon_error(err, api->TypeError, "invalid random state");
    return NULL;
  }
  return b.data;
}

/* Read a positive integer bound argument. */
static int get_bound(ArgonNativeAPI *api, ArgonObject *obj, ArgonError *err,
                     uint64_t *out) {
  int64_t n = api->argon_to_i64(obj, err);
  if (api->is_error(err))
    return -1;
  if (n <= 0) {
    api->throw_argon_error(err, api->RuntimeError,
                           "bound must be greater than 0, got %" PRId64, n);
    return -1;
  }
  *out = (uint64_t)n;
  return 0;
}

/* Read a non-negative size argument. */
static int get_size(ArgonNativeAPI *api, ArgonObject *obj, ArgonError *err,
                    size_t *out) {
  int64_t n = api->argon_to_i64(obj, err);
  if (api->is_error(err))
    return -1;
  if (n < 0) {
    api->throw_argon_error(err, api->RuntimeError,
                           "size cannot be negative, got %" PRId64, n);
    return -1;
  }
  *out = (size_t)n;
  return 0;
}

/* ------------------------------------------------------------------
 * Secure (OS CSPRNG) functions
 * ------------------------------------------------------------------ */

ARGON_FUNCTION(random_os_seed, {
  (void)state;
  (void)argv;
  if (api->fix_to_arg_size(0, argc, err))
    return api->ARGON_NULL;

  int64_t seed;
  if (random_os_bytes(&seed, sizeof(seed)) != 0)
    return api->throw_argon_error(err, api->RuntimeError, OS_RNG_ERROR);
  return api->i64_to_argon(seed);
})

ARGON_FUNCTION(random_bytes, {
  (void)state;
  if (api->fix_to_arg_size(1, argc, err))
    return api->ARGON_NULL;

  size_t n;
  if (get_size(api, argv[0], err, &n) != 0)
    return api->ARGON_NULL;

  ArgonObject *out = api->create_argon_buffer(n);
  struct buffer b = api->argon_buffer_to_buffer(out, err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  if (random_os_bytes(b.data, n) != 0)
    return api->throw_argon_error(err, api->RuntimeError, OS_RNG_ERROR);
  return out;
})

ARGON_FUNCTION(random_secure_number, {
  (void)state;
  (void)argv;
  if (api->fix_to_arg_size(0, argc, err))
    return api->ARGON_NULL;

  double d;
  if (random_os_double(&d) != 0)
    return api->throw_argon_error(err, api->RuntimeError, OS_RNG_ERROR);
  return api->double_to_argon(d);
})

ARGON_FUNCTION(random_secure_below, {
  (void)state;
  if (api->fix_to_arg_size(1, argc, err))
    return api->ARGON_NULL;

  uint64_t bound, x;
  if (get_bound(api, argv[0], err, &bound) != 0)
    return api->ARGON_NULL;
  if (random_os_below(bound, &x) != 0)
    return api->throw_argon_error(err, api->RuntimeError, OS_RNG_ERROR);
  return api->i64_to_argon((int64_t)x);
})

/* ------------------------------------------------------------------
 * Deterministic PCG32 functions
 * ------------------------------------------------------------------ */

ARGON_FUNCTION(random_seed, {
  (void)state;
  if (api->fix_to_arg_size(1, argc, err))
    return api->ARGON_NULL;

  int64_t seed = api->argon_to_i64(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  ArgonObject *random = api->create_argon_buffer(sizeof(Random));
  struct buffer random_buffer = api->argon_buffer_to_buffer(random, err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  random_seed(random_buffer.data, (uint64_t)seed);

  return random;
})

ARGON_FUNCTION(random_next_number, {
  (void)state;
  if (api->fix_to_arg_size(1, argc, err))
    return api->ARGON_NULL;

  Random *r = get_state(api, argv[0], err);
  if (!r)
    return api->ARGON_NULL;
  return api->double_to_argon(random_next_double(r));
})

ARGON_FUNCTION(random_next_below, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  Random *r = get_state(api, argv[0], err);
  if (!r)
    return api->ARGON_NULL;
  uint64_t bound;
  if (get_bound(api, argv[1], err, &bound) != 0)
    return api->ARGON_NULL;
  return api->i64_to_argon((int64_t)random_next_below(r, bound));
})

ARGON_FUNCTION(random_next_bytes, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  Random *r = get_state(api, argv[0], err);
  if (!r)
    return api->ARGON_NULL;
  size_t n;
  if (get_size(api, argv[1], err, &n) != 0)
    return api->ARGON_NULL;

  ArgonObject *out = api->create_argon_buffer(n);
  struct buffer b = api->argon_buffer_to_buffer(out, err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  random_next_bytes(r, b.data, n);
  return out;
})

void argon_module_init(ArgonState *vm, ArgonNativeAPI *api, ArgonError *err,
                       ArgonObjectRegister *reg) {
  (void)vm;
  (void)err;
  REGISTER_ARGON_FUNCTION(random_os_seed)
  REGISTER_ARGON_FUNCTION(random_bytes)
  REGISTER_ARGON_FUNCTION(random_secure_number)
  REGISTER_ARGON_FUNCTION(random_secure_below)
  REGISTER_ARGON_FUNCTION(random_seed)
  REGISTER_ARGON_FUNCTION(random_next_number)
  REGISTER_ARGON_FUNCTION(random_next_below)
  REGISTER_ARGON_FUNCTION(random_next_bytes)
}
