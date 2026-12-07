// SPDX-FileCopyrightText: 2025, 2026 William Bell
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "random.h"
#include <stdint.h>
#include <string.h>

/* ==================================================================
 * Operating system CSPRNG
 * ================================================================== */

#if defined(_WIN32)

#include <windows.h>
#include <bcrypt.h>

int random_os_bytes(void *buf, size_t n) {
    unsigned char *p = buf;
    while (n > 0) {
        ULONG chunk = n > 0x7fffffffUL ? 0x7fffffffUL : (ULONG)n;
        if (BCryptGenRandom(NULL, p, chunk,
                            BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
            return -1;
        p += chunk;
        n -= chunk;
    }
    return 0;
}

#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || \
    defined(__NetBSD__)

#include <stdlib.h>

int random_os_bytes(void *buf, size_t n) {
    /* arc4random_buf is backed by the kernel CSPRNG and cannot fail. */
    arc4random_buf(buf, n);
    return 0;
}

#else /* Linux / POSIX */

#include <errno.h>
#include <fcntl.h>
#include <sys/random.h>
#include <unistd.h>

static int read_urandom(unsigned char *p, size_t n) {
    int fd;
    do {
        fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0)
        return -1;
    while (n > 0) {
        ssize_t r = read(fd, p, n);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            close(fd);
            return -1;
        }
        if (r == 0) {
            close(fd);
            return -1;
        }
        p += r;
        n -= (size_t)r;
    }
    close(fd);
    return 0;
}

int random_os_bytes(void *buf, size_t n) {
    unsigned char *p = buf;
    while (n > 0) {
        ssize_t r = getrandom(p, n, 0);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            if (errno == ENOSYS) /* very old kernel without getrandom */
                return read_urandom(p, n);
            return -1;
        }
        p += r;
        n -= (size_t)r;
    }
    return 0;
}

#endif

int random_os_below(uint64_t bound, uint64_t *out) {
    if (bound == 0)
        return -1;
    /* Rejection sampling: discard the bottom 2^64 mod bound values so every
     * result in [0, bound) is equally likely. */
    uint64_t threshold = (0 - bound) % bound;
    for (;;) {
        uint64_t x;
        if (random_os_bytes(&x, sizeof(x)) != 0)
            return -1;
        if (x >= threshold) {
            *out = x % bound;
            return 0;
        }
    }
}

int random_os_double(double *out) {
    uint64_t x;
    if (random_os_bytes(&x, sizeof(x)) != 0)
        return -1;
    *out = (double)(x >> 11) / 9007199254740992.0; /* 53 bits / 2^53 */
    return 0;
}

/* ==================================================================
 * PCG32 (deterministic, non-crypto)
 * Public domain reference: https://www.pcg-random.org/
 *
 * This implementation is:
 *  - fully deterministic
 *  - endian-safe
 *  - identical across OSes and architectures
 * ================================================================== */

static uint32_t pcg32_next(Random *r) {
    uint64_t oldstate = r->state;

    /* Advance internal state */
    r->state = oldstate * 6364136223846793005ULL + (r->inc | 1ULL);

    /* Output function (XSH RR) */
    uint32_t xorshifted = (uint32_t)(((oldstate >> 18u) ^ oldstate) >> 27u);
    uint32_t rot = (uint32_t)(oldstate >> 59u);

    return (xorshifted >> rot) | (xorshifted << ((-rot) & 31));
}

void random_seed(Random *r, uint64_t seed) {
    /* Recommended PCG seeding sequence */
    r->state = 0ULL;
    r->inc   = (seed << 1u) | 1u;
    pcg32_next(r);
    r->state += seed;
    pcg32_next(r);
}

uint32_t random_next_u32(Random *r) {
    return pcg32_next(r);
}

uint64_t random_next_u64(Random *r) {
    uint64_t hi = pcg32_next(r);
    uint64_t lo = pcg32_next(r);
    return (hi << 32) | lo;
}

double random_next_double(Random *r) {
    uint32_t a = random_next_u32(r) >> 5;  // top 27 bits
    uint32_t b = random_next_u32(r) >> 6;  // top 26 bits

    uint64_t combined = ((uint64_t)a << 26) | b; // 53-bit integer

    return combined / 9007199254740992.0; // 2^53
}

uint64_t random_next_below(Random *r, uint64_t bound) {
    uint64_t threshold = (0 - bound) % bound;
    for (;;) {
        uint64_t x = random_next_u64(r);
        if (x >= threshold)
            return x % bound;
    }
}

void random_next_bytes(Random *r, void *buf, size_t n) {
    unsigned char *p = buf;
    while (n > 0) {
        uint32_t x = pcg32_next(r);
        /* little endian byte order, so output is identical everywhere */
        for (int i = 0; i < 4 && n > 0; i++, n--) {
            *p++ = (unsigned char)(x & 0xff);
            x >>= 8;
        }
    }
}
