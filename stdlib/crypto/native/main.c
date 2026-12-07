// SPDX-FileCopyrightText: 2026 William Bell
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "Argon.h"
#include "sha256.h"

/* Accept either a buffer or a string as raw bytes. */
static int get_bytes(ArgonNativeAPI *api, ArgonObject *obj, ArgonError *err,
                     const char *name, const void **data, size_t *len) {
  switch (api->argon_get_ArgonType(obj)) {
  case TYPE_BUFFER: {
    struct buffer b = api->argon_buffer_to_buffer(obj, err);
    if (api->is_error(err))
      return -1;
    *data = b.data;
    *len = b.size;
    return 0;
  }
  case TYPE_STRING: {
    struct string s = api->argon_to_string(obj, err);
    if (api->is_error(err))
      return -1;
    *data = s.data;
    *len = s.length;
    return 0;
  }
  default:
    api->throw_argon_error(err, api->TypeError,
                           "%s must be a buffer or a string", name);
    return -1;
  }
}

static ArgonObject *digest_to_buffer(ArgonNativeAPI *api, ArgonError *err,
                                     const unsigned char *digest) {
  ArgonObject *out = api->create_argon_buffer(SHA256_DIGEST_SIZE);
  struct buffer b = api->argon_buffer_to_buffer(out, err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  memcpy(b.data, digest, SHA256_DIGEST_SIZE);
  return out;
}

// sha256(data) -> 32 byte buffer
ARGON_FUNCTION(crypto_sha256, {
  (void)state;
  if (api->fix_to_arg_size(1, argc, err))
    return api->ARGON_NULL;
  const void *data;
  size_t len;
  if (get_bytes(api, argv[0], err, "data", &data, &len) != 0)
    return api->ARGON_NULL;

  unsigned char digest[SHA256_DIGEST_SIZE];
  sha256(data, len, digest);
  return digest_to_buffer(api, err, digest);
})

// hmac_sha256(key, message) -> 32 byte buffer
ARGON_FUNCTION(crypto_hmac_sha256, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;
  const void *key, *msg;
  size_t key_len, msg_len;
  if (get_bytes(api, argv[0], err, "key", &key, &key_len) != 0)
    return api->ARGON_NULL;
  if (get_bytes(api, argv[1], err, "message", &msg, &msg_len) != 0)
    return api->ARGON_NULL;

  unsigned char digest[SHA256_DIGEST_SIZE];
  hmac_sha256(key, key_len, msg, msg_len, digest);
  return digest_to_buffer(api, err, digest);
})

// compare_digest(a, b) -> bool, in constant time
ARGON_FUNCTION(crypto_compare_digest, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;
  const void *a, *b;
  size_t a_len, b_len;
  if (get_bytes(api, argv[0], err, "a", &a, &a_len) != 0)
    return api->ARGON_NULL;
  if (get_bytes(api, argv[1], err, "b", &b, &b_len) != 0)
    return api->ARGON_NULL;

  return constant_time_equal(a, a_len, b, b_len) ? api->ARGON_TRUE
                                                 : api->ARGON_FALSE;
})

void argon_module_init(ArgonState *vm, ArgonNativeAPI *api, ArgonError *err,
                       ArgonObjectRegister *reg) {
  (void)vm;
  (void)err;
  REGISTER_ARGON_FUNCTION(crypto_sha256)
  REGISTER_ARGON_FUNCTION(crypto_hmac_sha256)
  REGISTER_ARGON_FUNCTION(crypto_compare_digest)
}
