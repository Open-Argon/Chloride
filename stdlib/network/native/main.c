// SPDX-FileCopyrightText: 2025, 2026 William Bell
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "Argon.h"
#include "ArgonFunction.h"
#include "socket.h"
#include <inttypes.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

ARGON_FUNCTION(net_init, {
  (void)argv;
  (void)state;
  if (api->fix_to_arg_size(0, argc, err))
    return api->ARGON_NULL;

  net_init();
  return api->ARGON_NULL;
})

ARGON_FUNCTION(net_cleanup, {
  (void)argv;
  (void)state;
  if (api->fix_to_arg_size(0, argc, err))
    return api->ARGON_NULL;

  net_cleanup();
  return api->ARGON_NULL;
})

// net_listen(port, host or null, backlog, error type)
ARGON_FUNCTION(net_listen, {
  (void)state;
  if (api->fix_to_arg_size(4, argc, err))
    return api->ARGON_NULL;

  int64_t port = api->argon_to_i64(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  char *host = NULL;
  if (argv[1] != api->ARGON_NULL) {
    struct string host_string = api->argon_to_string(argv[1], err);
    if (api->is_error(err))
      return api->ARGON_NULL;
    host = api->malloc(host_string.length + 1);
    memcpy(host, host_string.data, host_string.length);
    host[host_string.length] = '\0';
  }

  int64_t backlog = api->argon_to_i64(argv[2], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  socket_t server_socket = net_listen(host, (int)port, (int)backlog);
#ifdef _WIN32
  if (server_socket == INVALID_SOCKET)
#else
  if (server_socket < 0)
#endif
    return api->throw_argon_error(
        err, argv[3], "failed to open a tcp socket on %s:%" PRId64,
        host ? host : "*", port);

  ArgonObject *server_socket_buffer_object =
      api->create_argon_buffer(sizeof(socket_t));
  struct buffer server_socket_buffer =
      api->argon_buffer_to_buffer(server_socket_buffer_object, err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  memcpy(server_socket_buffer.data, &server_socket, server_socket_buffer.size);
  return server_socket_buffer_object;
})

// net_accept(server, error type) -> [socket, peer address, peer port]
ARGON_FUNCTION(net_accept, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  struct buffer server_socket_buffer =
      api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  socket_t server_socket = *(socket_t *)server_socket_buffer.data;

  char address[64];
  int port = 0;
  socket_t connection_socket =
      net_accept(server_socket, address, sizeof(address), &port);
#ifdef _WIN32
  if (connection_socket == INVALID_SOCKET)
#else
  if (connection_socket < 0)
#endif
    return api->throw_argon_error(err, argv[1],
                                  "failed to accept a socket connection");

  ArgonObject *connection_socket_buffer_object =
      api->create_argon_buffer(sizeof(socket_t));
  struct buffer connection_socket_buffer =
      api->argon_buffer_to_buffer(connection_socket_buffer_object, err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  memcpy(connection_socket_buffer.data, &connection_socket,
         connection_socket_buffer.size);

  ArgonObject *items[3] = {
      connection_socket_buffer_object,
      address[0] ? ARGON_STRING_FROM_C_STRING(address) : api->ARGON_NULL,
      api->i64_to_argon(port),
  };
  return api->create_argon_array(items, 3);
})

ARGON_FUNCTION(net_send, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  struct buffer connection_socket_buffer =
      api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  socket_t connection_socket = *(socket_t *)connection_socket_buffer.data;

  struct buffer data_buffer = api->argon_buffer_to_buffer(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  return api->i64_to_argon(
      net_send(connection_socket, data_buffer.data, data_buffer.size));
})

ARGON_FUNCTION(net_send_string, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  struct buffer connection_socket_buffer =
      api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  socket_t connection_socket = *(socket_t *)connection_socket_buffer.data;

  struct string data_string = api->argon_to_string(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  return api->i64_to_argon(
      net_send(connection_socket, data_string.data, data_string.length));
})

ARGON_FUNCTION(net_recv, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  struct buffer connection_socket_buffer =
      api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  socket_t connection_socket = *(socket_t *)connection_socket_buffer.data;

  struct buffer data_buffer = api->argon_buffer_to_buffer(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  return api->i64_to_argon(
      net_recv(connection_socket, data_buffer.data, data_buffer.size));
})

ARGON_FUNCTION(net_recv_string, {
  (void)state;
  (void)argv;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  struct buffer connection_socket_buffer =
      api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  socket_t connection_socket = *(socket_t *)connection_socket_buffer.data;

  int64_t size = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  void *data = malloc(size);

  int n = net_recv(connection_socket, data, size);

  ArgonObject* str_obj = api->string_to_argon((struct string){data, n});
  free(data);
  return str_obj;
})

ARGON_FUNCTION(net_close, {
  (void)state;
  if (api->fix_to_arg_size(1, argc, err))
    return api->ARGON_NULL;

  struct buffer socket_buffer = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  socket_t socket = *(socket_t *)socket_buffer.data;
  net_close(socket);
  return api->ARGON_NULL;
})

ARGON_FUNCTION(net_connect, {
  (void)state;
  if (api->fix_to_arg_size(3, argc, err))
    return api->ARGON_NULL;

  struct string host = api->argon_to_string(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  int64_t port = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  socket_t sock = net_connect(host.data, (int)port);
#ifdef _WIN32
  if (sock == INVALID_SOCKET)
#else
  if (sock < 0)
#endif
    return api->throw_argon_error(
        err, argv[2], "failed to connect to %s:%" PRId64, host.data, port);

  ArgonObject *buf_obj = api->create_argon_buffer(sizeof(socket_t));
  struct buffer buf = api->argon_buffer_to_buffer(buf_obj, err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  memcpy(buf.data, &sock, buf.size);
  return buf_obj;
})

ARGON_FUNCTION(net_set_nonblocking, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  struct buffer socket_buf = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  socket_t sock = *(socket_t *)socket_buf.data;

  int64_t enable = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  return api->i64_to_argon(net_set_nonblocking(sock, (int)enable));
})

ARGON_FUNCTION(net_poll, {
  (void)state;
  if (api->fix_to_arg_size(4, argc, err))
    return api->ARGON_NULL;

  struct buffer socket_buf = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  socket_t sock = *(socket_t *)socket_buf.data;

  int64_t want_read = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  int64_t want_write = api->argon_to_i64(argv[2], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  int64_t timeout_ms = api->argon_to_i64(argv[3], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  return api->i64_to_argon(
      net_poll(sock, (int)want_read, (int)want_write, (int)timeout_ms));
})

ARGON_FUNCTION(net_peek, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  struct buffer socket_buf = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  socket_t sock = *(socket_t *)socket_buf.data;

  struct buffer data_buf = api->argon_buffer_to_buffer(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  return api->i64_to_argon(net_peek(sock, data_buf.data, (int)data_buf.size));
})

ARGON_FUNCTION(net_set_opt, {
  (void)state;
  if (api->fix_to_arg_size(3, argc, err))
    return api->ARGON_NULL;

  struct buffer socket_buf = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  socket_t sock = *(socket_t *)socket_buf.data;

  int64_t opt = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  int64_t value = api->argon_to_i64(argv[2], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  return api->i64_to_argon(net_set_opt(sock, (int)opt, (int)value));
})

/* ---------------------------------------------------------------------
   WebSocket helpers (RFC 6455)
   --------------------------------------------------------------------- */

/* SHA-1, only for the WebSocket handshake (which requires it). */
struct ws_sha1 {
  uint32_t h[5];
  uint64_t length;
  unsigned char block[64];
  size_t used;
};

#define WS_ROL(v, n) (((v) << (n)) | ((v) >> (32 - (n))))

static void ws_sha1_block(struct ws_sha1 *c, const unsigned char *p) {
  uint32_t w[80];
  for (int i = 0; i < 16; i++)
    w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 |
           (uint32_t)p[i * 4 + 2] << 8 | (uint32_t)p[i * 4 + 3];
  for (int i = 16; i < 80; i++)
    w[i] = WS_ROL(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  uint32_t a = c->h[0], b = c->h[1], cc = c->h[2], d = c->h[3], e = c->h[4];
  for (int i = 0; i < 80; i++) {
    uint32_t f, k;
    if (i < 20) {
      f = (b & cc) | (~b & d);
      k = 0x5A827999;
    } else if (i < 40) {
      f = b ^ cc ^ d;
      k = 0x6ED9EBA1;
    } else if (i < 60) {
      f = (b & cc) | (b & d) | (cc & d);
      k = 0x8F1BBCDC;
    } else {
      f = b ^ cc ^ d;
      k = 0xCA62C1D6;
    }
    uint32_t t = WS_ROL(a, 5) + f + e + k + w[i];
    e = d;
    d = cc;
    cc = WS_ROL(b, 30);
    b = a;
    a = t;
  }
  c->h[0] += a;
  c->h[1] += b;
  c->h[2] += cc;
  c->h[3] += d;
  c->h[4] += e;
}

static void ws_sha1_update(struct ws_sha1 *c, const unsigned char *data,
                           size_t n) {
  c->length += n;
  while (n--) {
    c->block[c->used++] = *data++;
    if (c->used == 64) {
      ws_sha1_block(c, c->block);
      c->used = 0;
    }
  }
}

static void ws_sha1(const unsigned char *data, size_t n,
                    unsigned char out[20]) {
  struct ws_sha1 c = {{0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476,
                       0xC3D2E1F0},
                      0,
                      {0},
                      0};
  ws_sha1_update(&c, data, n);
  uint64_t bits = c.length * 8;
  unsigned char pad = 0x80;
  ws_sha1_update(&c, &pad, 1);
  unsigned char zero = 0;
  while (c.used != 56)
    ws_sha1_update(&c, &zero, 1);
  unsigned char len[8];
  for (int i = 0; i < 8; i++)
    len[i] = (unsigned char)(bits >> (56 - 8 * i));
  ws_sha1_update(&c, len, 8);
  for (int i = 0; i < 5; i++) {
    out[i * 4] = (unsigned char)(c.h[i] >> 24);
    out[i * 4 + 1] = (unsigned char)(c.h[i] >> 16);
    out[i * 4 + 2] = (unsigned char)(c.h[i] >> 8);
    out[i * 4 + 3] = (unsigned char)c.h[i];
  }
}

static const char ws_base64_chars[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// websocket_accept(key) -> the Sec-WebSocket-Accept value for a client's
// Sec-WebSocket-Key
ARGON_FUNCTION(websocket_accept, {
  (void)state;
  if (api->fix_to_arg_size(1, argc, err))
    return api->ARGON_NULL;
  struct string key = api->argon_to_string(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  static const char guid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  if (key.length > 256)
    return api->throw_argon_error(err, api->TypeError,
                                  "WebSocket key too long");
  unsigned char input[256 + sizeof(guid)];
  memcpy(input, key.data, key.length);
  memcpy(input + key.length, guid, sizeof(guid) - 1);
  unsigned char digest[20];
  ws_sha1(input, key.length + sizeof(guid) - 1, digest);
  char out[29];
  int o = 0;
  for (int i = 0; i < 20; i += 3) {
    uint32_t v = (uint32_t)digest[i] << 16;
    if (i + 1 < 20)
      v |= (uint32_t)digest[i + 1] << 8;
    if (i + 2 < 20)
      v |= digest[i + 2];
    out[o++] = ws_base64_chars[(v >> 18) & 63];
    out[o++] = ws_base64_chars[(v >> 12) & 63];
    out[o++] = i + 1 < 20 ? ws_base64_chars[(v >> 6) & 63] : '=';
    out[o++] = i + 2 < 20 ? ws_base64_chars[v & 63] : '=';
  }
  out[o] = '\0';
  return ARGON_STRING_FROM_C_STRING(out);
})

// websocket_mask(data, mask) -> a copy of data XORed with the 4 byte mask
// (masking and unmasking are the same operation)
ARGON_FUNCTION(websocket_mask, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;
  struct buffer data = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  struct buffer mask = api->argon_buffer_to_buffer(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  if (mask.size != 4)
    return api->throw_argon_error(err, api->TypeError,
                                  "the mask must be 4 bytes");
  ArgonObject *result = api->create_argon_buffer(data.size);
  struct buffer out = api->argon_buffer_to_buffer(result, err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  const unsigned char *in = data.data;
  const unsigned char *m = mask.data;
  unsigned char *o = out.data;
  for (size_t i = 0; i < data.size; i++)
    o[i] = in[i] ^ m[i & 3];
  return result;
})

#ifndef NET_WITHOUT_TLS

ARGON_FUNCTION(tls_connect, {
  (void)state;
  if (api->fix_to_arg_size(5, argc, err))
    return api->ARGON_NULL;

  struct string host = api->argon_to_string(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  int64_t port = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  int64_t verify_peer = api->argon_to_i64(argv[2], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  /* argv[3]: ca_path, or ARGON_NULL to use the system default trust store */
  const char *ca_path = NULL;
  struct string ca_path_str = {0};
  if (argv[3] != api->ARGON_NULL) {
    ca_path_str = api->argon_to_string(argv[3], err);
    if (api->is_error(err))
      return api->ARGON_NULL;
    ca_path = ca_path_str.data;
  }

  tls_conn_t conn;
  if (!tls_connect(host.data, (int)port, (int)verify_peer, ca_path, &conn))
    return api->throw_argon_error(err, argv[4],
                                  "failed to establish TLS connection to "
                                  "%s:%" PRId64 ": %s",
                                  host.data, port, tls_last_error());

  ArgonObject *buf_obj = api->create_argon_buffer(sizeof(tls_conn_t));
  struct buffer buf = api->argon_buffer_to_buffer(buf_obj, err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  memcpy(buf.data, &conn, buf.size);
  return buf_obj;
})

ARGON_FUNCTION(tls_send, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  struct buffer conn_buffer = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  tls_conn_t *conn = conn_buffer.data;

  struct buffer data_buffer = api->argon_buffer_to_buffer(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  return api->i64_to_argon(tls_send(conn, data_buffer.data, data_buffer.size));
})

ARGON_FUNCTION(tls_send_string, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  struct buffer conn_buffer = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  tls_conn_t *conn = conn_buffer.data;

  struct string data_string = api->argon_to_string(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  return api->i64_to_argon(
      tls_send(conn, data_string.data, data_string.length));
})

ARGON_FUNCTION(tls_recv, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  struct buffer conn_buffer = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  tls_conn_t *conn = conn_buffer.data;

  struct buffer data_buffer = api->argon_buffer_to_buffer(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  return api->i64_to_argon(tls_recv(conn, data_buffer.data, data_buffer.size));
})

ARGON_FUNCTION(tls_recv_string, {
  (void)state;
  if (api->fix_to_arg_size(2, argc, err))
    return api->ARGON_NULL;

  struct buffer conn_buffer = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  tls_conn_t *conn = conn_buffer.data;

  int64_t size = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  void *data = malloc(size);

  int n = tls_recv(conn, data, size);
  if (n < 0) {
    n = 0;
  }

  ArgonObject* str_obj = api->string_to_argon((struct string){data, n});
  free(data);
  return str_obj;
})

ARGON_FUNCTION(tls_poll, {
  (void)state;
  if (api->fix_to_arg_size(4, argc, err))
    return api->ARGON_NULL;

  struct buffer conn_buffer = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  tls_conn_t *conn = conn_buffer.data;

  int64_t want_read = api->argon_to_i64(argv[1], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  int64_t want_write = api->argon_to_i64(argv[2], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  int64_t timeout_ms = api->argon_to_i64(argv[3], err);
  if (api->is_error(err))
    return api->ARGON_NULL;

  return api->i64_to_argon(
      tls_poll(conn, (int)want_read, (int)want_write, (int)timeout_ms));
})

ARGON_FUNCTION(tls_close, {
  (void)state;
  if (api->fix_to_arg_size(1, argc, err))
    return api->ARGON_NULL;

  struct buffer conn_buffer = api->argon_buffer_to_buffer(argv[0], err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  tls_conn_t *conn = conn_buffer.data;

  tls_close(conn);
  return api->ARGON_NULL;
})

ARGON_FUNCTION(tls_supported, {
  (void)argv;
  (void)state;
  if (api->fix_to_arg_size(0, argc, err))
    return api->ARGON_NULL;
  return api->ARGON_TRUE;
})

#else

ARGON_FUNCTION(tls_supported, {
  (void)argv;
  (void)state;
  if (api->fix_to_arg_size(0, argc, err))
    return api->ARGON_NULL;
  return api->ARGON_FALSE;
})

#endif // NET_WITH_TLS

void argon_module_init(ArgonState *vm, ArgonNativeAPI *api, ArgonError *err,
                       ArgonObjectRegister *reg) {
  (void)vm;
  (void)err;
  REGISTER_ARGON_FUNCTION(net_init)
  REGISTER_ARGON_FUNCTION(net_cleanup)
  REGISTER_ARGON_FUNCTION(net_listen)
  REGISTER_ARGON_FUNCTION(net_accept)
  REGISTER_ARGON_FUNCTION(net_send)
  REGISTER_ARGON_FUNCTION(net_send_string)
  REGISTER_ARGON_FUNCTION(net_recv)
  REGISTER_ARGON_FUNCTION(net_recv_string)
  REGISTER_ARGON_FUNCTION(net_close)
  REGISTER_ARGON_FUNCTION(net_connect)
  REGISTER_ARGON_FUNCTION(net_set_nonblocking)
  REGISTER_ARGON_FUNCTION(net_poll)
  REGISTER_ARGON_FUNCTION(net_peek)
  REGISTER_ARGON_FUNCTION(net_set_opt)
  REGISTER_ARGON_FUNCTION(websocket_accept)
  REGISTER_ARGON_FUNCTION(websocket_mask)
  REGISTER_ARGON_FUNCTION(tls_supported)
#ifndef NET_WITHOUT_TLS
  REGISTER_ARGON_FUNCTION(tls_connect)
  REGISTER_ARGON_FUNCTION(tls_send)
  REGISTER_ARGON_FUNCTION(tls_send_string)
  REGISTER_ARGON_FUNCTION(tls_recv)
  REGISTER_ARGON_FUNCTION(tls_recv_string)
  REGISTER_ARGON_FUNCTION(tls_poll)
  REGISTER_ARGON_FUNCTION(tls_close)
#endif
}