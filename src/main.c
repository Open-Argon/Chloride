/*
 * SPDX-FileCopyrightText: 2025, 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "../external/cwalk/include/cwalk.h"
#include "arobject.h"
#include "err.h"
#include "format.h"
#include "import.h"
#include "memory.h"
#include "runtime/internals/hashmap/hashmap.h"
#include "runtime/objects/literals/literals.h"
#include "runtime/objects/object.h"
#include "runtime/objects/string/string.h"
#include "runtime/runtime.h"
#include "shell.h"
#include "version.h"

#include <locale.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef _WIN32
#include <windows.h>
#endif

atomic_int thread_count = 0;

int get_current_directory(char *buffer, size_t size) {

#ifdef _WIN32
  if (GetCurrentDirectoryA(size, buffer) == 0) {
    return -1;
  }
#else
  if (getcwd(buffer, size) == NULL) {
    return -1;
  }
#endif

  return 0;
}

volatile sig_atomic_t KeyboardInterrupted = 0;

void sigint_handler(int signum) { KeyboardInterrupted = signum; }

int g_argc;
char **g_argv;

// argon --check FILE      checks FILE for syntax errors without running it
// argon --check - [PATH]  checks source read from stdin (PATH is used in the
//                         error, e.g. the file an editor has open)
// Prints one line of JSON: {"ok":true} or the error (see output_err_json).
// Exit status: 0 if the code is valid, 1 if not, 2 on bad usage.
// Reads all of in into a malloc'd buffer (NULL when out of memory).
static char *read_all(FILE *in, size_t *length) {
  size_t capacity = 65536;
  char *data = malloc(capacity);
  size_t n;
  *length = 0;
  while (data && (n = fread(data + *length, 1, capacity - *length, in)) > 0) {
    *length += n;
    if (*length == capacity) {
      capacity *= 2;
      char *bigger = realloc(data, capacity);
      if (!bigger)
        free(data);
      data = bigger;
    }
  }
  return data;
}

static int check_syntax(int argc, char *argv[]) {
  if (argc < 3) {
    fprintf(stderr, "usage: argon --check FILE | argon --check - [PATH]\n");
    return 2;
  }
  bool from_stdin = strcmp(argv[2], "-") == 0;
  char *path = from_stdin ? (argc >= 4 ? argv[3] : "<stdin>") : argv[2];
  FILE *in = from_stdin ? stdin : fopen(argv[2], "rb");
  if (!in) {
    fprintf(stderr, "argon: cannot open %s\n", argv[2]);
    return 2;
  }
  size_t length;
  char *source = read_all(in, &length);
  if (!from_stdin)
    fclose(in);
  if (!source) {
    fprintf(stderr, "argon: out of memory\n");
    return 2;
  }
  ArErr err = {.ptr = ARGON_NULL};
  compile_argon_source(path, source, length, false, &err);
  free(source);
  if (is_error(&err)) {
    output_err_json(&err, stdout);
    return 1;
  }
  printf("{\"ok\":true}\n");
  return 0;
}

// argon --format [--line-length N] FILE...   formats the files in place
// argon --format [--line-length N] - [PATH]  formats source read from stdin
//     and writes it to stdout; an error is printed to stderr as JSON (see
//     output_err_json)
// Lines longer than N characters (default 100, 0 for no limit) are split
// inside brackets. Code with a syntax error is never changed. Exit status: 0
// on success, 1 if any file could not be formatted, 2 on bad usage.
static int format_files(int argc, char *argv[]) {
  const char *usage = "usage: argon --format [--line-length N] FILE...\n"
                      "       argon --format [--line-length N] - [PATH]\n";
  // --line-length may come anywhere (editors put it last, where older
  // versions of argon ignore it)
  size_t line_length = FORMAT_DEFAULT_LINE_LENGTH;
  // (not freed: main returns straight after)
  char **args = malloc((size_t)argc * sizeof(char *));
  int count = 0;
  for (int i = 2; args && i < argc; i++) {
    if (strcmp(argv[i], "--line-length") == 0) {
      char *end = NULL;
      long value = i + 1 < argc ? strtol(argv[i + 1], &end, 10) : -1;
      if (!end || *end || value < 0) {
        fprintf(stderr, "%s", usage);
        free(args);
        return 2;
      }
      line_length = (size_t)value;
      i++;
    } else {
      args[count++] = argv[i];
    }
  }
  if (!args || count == 0) {
    fprintf(stderr, "%s", usage);
    free(args);
    return 2;
  }
  argv = args;
  argc = count;
  int first = 0;
  if (strcmp(argv[first], "-") == 0) {
    char *path = argc > first + 1 ? argv[first + 1] : "<stdin>";
    size_t length, formatted_length;
    char *source = read_all(stdin, &length);
    if (!source) {
      fprintf(stderr, "argon: out of memory\n");
      return 2;
    }
    ArErr err = {.ptr = ARGON_NULL};
    char *formatted =
        format_argon_source(path, source, length, line_length,
                            &formatted_length, &err);
    free(source);
    if (!formatted) {
      output_err_json(&err, stderr);
      return 1;
    }
    fwrite(formatted, 1, formatted_length, stdout);
    free(formatted);
    return 0;
  }
  int status = 0;
  for (int i = first; i < argc; i++) {
    FILE *in = fopen(argv[i], "rb");
    if (!in) {
      fprintf(stderr, "argon: cannot open %s\n", argv[i]);
      status = 1;
      continue;
    }
    size_t length, formatted_length;
    char *source = read_all(in, &length);
    fclose(in);
    if (!source) {
      fprintf(stderr, "argon: out of memory\n");
      return 2;
    }
    ArErr err = {.ptr = ARGON_NULL};
    char *formatted =
        format_argon_source(argv[i], source, length, line_length,
                            &formatted_length, &err);
    if (!formatted) {
      output_err(&err);
      status = 1;
    } else if (formatted_length != length ||
               memcmp(formatted, source, length) != 0) {
      FILE *out = fopen(argv[i], "wb");
      if (!out || fwrite(formatted, 1, formatted_length, out) !=
                      formatted_length) {
        fprintf(stderr, "argon: cannot write %s\n", argv[i]);
        status = 1;
      } else {
        printf("formatted %s\n", argv[i]);
      }
      if (out)
        fclose(out);
    }
    free(formatted);
    free(source);
  }
  return status;
}

int main(int argc, char *argv[]) {
  g_argc = argc;
  g_argv = argv;
  if (argc >= 2 && strcmp(argv[1], "--version") == 0) {
    printf("%s\n", VERSION);
    return 0;
  }
  setlocale(LC_ALL, "");
  ar_memory_init();
  // generate_siphash_key(siphash_key);
  init_built_in_field_hashes();
  bootstrap_types();
  bootstrap_globals();

  imported_hash_table = createHashmap_GC();
  importing_hash_table = createHashmap_GC();
  // runtime_hash_table = createHashmap_GC();
  get_current_directory(CWD, sizeof(CWD));
  get_executable_path(EXC, sizeof(EXC));
  cwk_path_get_absolute(EXC, "..", EXC_DIR, sizeof(EXC_DIR));
  CWD_ARGON = new_string_object_null_terminated(CWD);
  EXC_ARGON = new_string_object_null_terminated(EXC);
  if (argc <= 1)
    return shell();
  if (strcmp(argv[1], "--check") == 0)
    return check_syntax(argc, argv);
  if (strcmp(argv[1], "--format") == 0)
    return format_files(argc, argv);
#ifdef _WIN32
  signal(SIGINT, sigint_handler);
#else
  struct sigaction sa = {0};
  sa.sa_handler = sigint_handler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = 0;
  sigaction(SIGINT, &sa, NULL);
#endif
  char *path_non_absolute = argv[1];
  ArErr err = {.ptr = ARGON_NULL};

  ar_import(CWD, path_non_absolute, &err, true);
  if (is_error(&err)) {
    output_err(&err);
    return 1;
  }
  ar_memory_shutdown();
  // Your main thread code
  return 0;
}