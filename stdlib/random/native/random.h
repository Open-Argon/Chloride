// SPDX-FileCopyrightText: 2025, 2026 William Bell
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef RANDOM_H
#define RANDOM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------
 * Operating system CSPRNG
 *
 * These read from the OS cryptographically secure random number
 * generator (getrandom / arc4random_buf / BCryptGenRandom). They are
 * thread-safe and unpredictable. They never fall back to a weak source:
 * on failure they return -1 and the caller must report an error.
 * ------------------------------------------------------------------ */

/* Fill buf with n secure random bytes. Returns 0 on success, -1 on error. */
int random_os_bytes(void *buf, size_t n);

/* Secure uniform integer in [0, bound). bound must be > 0.
 * Returns 0 on success, -1 on error. */
int random_os_below(uint64_t bound, uint64_t *out);

/* Secure double in [0.0, 1.0), 53-bit precision.
 * Returns 0 on success, -1 on error. */
int random_os_double(double *out);

/* ------------------------------------------------------------------
 * Deterministic non-crypto PRNG (PCG32)
 *
 * Reproducible from a seed. NOT suitable for anything security related
 * (tokens, keys, passwords, session ids...). Not thread-safe: a single
 * state must not be shared between threads without a lock.
 * ------------------------------------------------------------------ */

typedef struct {
    uint64_t state;
    uint64_t inc;
} Random;

/* Initialize with a deterministic seed */
void random_seed(Random *r, uint64_t seed);

/* Next random 32-bit unsigned integer */
uint32_t random_next_u32(Random *r);

/* Next random 64-bit unsigned integer */
uint64_t random_next_u64(Random *r);

/* Next random double in [0.0, 1.0), 53-bit precision */
double random_next_double(Random *r);

/* Uniform integer in [0, bound) without modulo bias. bound must be > 0. */
uint64_t random_next_below(Random *r, uint64_t bound);

/* Fill buf with n pseudo random bytes */
void random_next_bytes(Random *r, void *buf, size_t n);

#ifdef __cplusplus
}
#endif

#endif /* RANDOM_H */
