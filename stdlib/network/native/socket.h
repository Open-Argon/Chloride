// SPDX-FileCopyrightText: 2025, 2026 William Bell
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#pragma once

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET socket_t;
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  typedef int socket_t;
#endif
#include <stdbool.h>

int  net_init(void);
void net_cleanup(void);
// net_listen: host NULL = every interface. backlog <= 0 uses SOMAXCONN.
socket_t net_listen(const char *host, int port, int backlog);
// net_accept: fills address (the peer's IP, as text) and port when given.
socket_t net_accept(socket_t server, char *address, size_t address_size,
                    int *port);
int  net_send(socket_t s, const void *buf, int len);
int  net_recv(socket_t s, void *buf, int len);
void net_close(socket_t s);

// net_connect: client-side connect to host:port. Returns socket or -1/INVALID_SOCKET.
socket_t net_connect(const char *host, int port);

// net_set_nonblocking: 1 = non-blocking, 0 = blocking. Returns 0 on success, -1 on error.
int net_set_nonblocking(socket_t s, int enable);

// net_poll: wait up to timeout_ms for readability (want_read) and/or writability (want_write).
// Returns a bitmask: bit 0 = readable, bit 1 = writable, -1 on error, 0 on timeout.
#define NET_POLL_READ  (1 << 0)
#define NET_POLL_WRITE (1 << 1)
int net_poll(socket_t s, int want_read, int want_write, int timeout_ms);

// net_peek: like net_recv but leaves data in the kernel buffer. Returns bytes peeked.
int net_peek(socket_t s, void *buf, int len);

// net_set_opt: set common socket options. Returns 0 on success, -1 on error.
#define NET_OPT_KEEPALIVE  1   // SO_KEEPALIVE
#define NET_OPT_NODELAY    2   // TCP_NODELAY  (disable Nagle)
#define NET_OPT_REUSEADDR  3   // SO_REUSEADDR
#define NET_OPT_RCVTIMEO   4   // SO_RCVTIMEO  (value = ms)
#define NET_OPT_SNDTIMEO   5   // SO_SNDTIMEO  (value = ms)
int net_set_opt(socket_t s, int opt, int value);

// ---------------------------------------------------------------------
// Optional TLS support (client-side only), backed by OpenSSL.
// Compiled in only when NET_WITH_TLS is defined by the build system.
// ---------------------------------------------------------------------
#ifndef NET_WITHOUT_TLS

typedef struct tls_conn {
  socket_t sock;
  struct ssl_ctx_st *ctx;
  struct ssl_st *ssl;
} tls_conn_t;

// tls_connect: opens a TCP connection to host:port and performs a TLS
// handshake, with SNI set to `host`.
//   verify_peer   - non-zero to verify the server certificate/hostname
//                    (recommended); zero disables verification entirely.
//   ca_path       - optional path to a CA bundle (PEM) file. NULL uses the
//                    system default trust store.
// Returns a heap-allocated tls_conn_t* on success, NULL on failure.
bool tls_connect(const char *host, int port, int verify_peer,
                       const char *ca_path, tls_conn_t *conn);

// tls_send / tls_recv: like net_send/net_recv but over the TLS session.
// Return >0 bytes transferred, 0 on clean shutdown, <0 on error.
int tls_send(tls_conn_t *conn, const void *buf, int len);
int tls_recv(tls_conn_t *conn, void *buf, int len);

// tls_poll: wait up to timeout_ms for the underlying socket to become
// readable/writable. Same bitmask semantics as net_poll.
int tls_poll(tls_conn_t *conn, int want_read, int want_write, int timeout_ms);

// tls_close: shuts down the TLS session, closes the socket, and frees conn.
void tls_close(tls_conn_t *conn);

// tls_last_error: returns a static, human-readable description of the most
// recent OpenSSL error on the calling thread (best-effort, not conn-scoped).
const char *tls_last_error(void);

#endif // NET_WITH_TLS