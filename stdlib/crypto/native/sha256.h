// SPDX-FileCopyrightText: 2026 William Bell
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef CRYPTO_SHA256_H
#define CRYPTO_SHA256_H

#include <stddef.h>
#include <stdint.h>

#define SHA256_BLOCK_SIZE 64
#define SHA256_DIGEST_SIZE 32

typedef struct {
    uint32_t h[8];
    uint64_t length; /* total bytes processed */
    unsigned char block[SHA256_BLOCK_SIZE];
    size_t used;     /* bytes currently in block */
} Sha256;

void sha256_init(Sha256 *ctx);
void sha256_update(Sha256 *ctx, const void *data, size_t n);
void sha256_final(Sha256 *ctx, unsigned char out[SHA256_DIGEST_SIZE]);

/* One-shot helpers */
void sha256(const void *data, size_t n, unsigned char out[SHA256_DIGEST_SIZE]);
void hmac_sha256(const void *key, size_t key_len, const void *msg,
                 size_t msg_len, unsigned char out[SHA256_DIGEST_SIZE]);

/* Compares in time that depends only on the lengths, never the contents.
 * Returns 1 when equal, 0 otherwise. */
int constant_time_equal(const void *a, size_t a_len, const void *b,
                        size_t b_len);

/* Overwrite memory in a way the compiler will not optimise away. */
void secure_zero(void *p, size_t n);

#endif /* CRYPTO_SHA256_H */
