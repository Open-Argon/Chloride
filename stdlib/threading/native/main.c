/*
 * SPDX-FileCopyrightText: 2025, 2026 William Bell
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 */

// NOTE: This threading library interacts directly with the Boehm GC and the
// Argon runtime, which requires some intentional deviations from normal rules:
//
// 1. Thread arguments are allocated using GC_MALLOC_UNCOLLECTABLE to prevent
//    the GC from freeing them while a thread is still running. This is
//    necessary because the thread may hold pointers to Argon objects outside
//    the interpreter.
//
// 2. Detached threads are responsible for freeing their own thread argument
// memory
//    once they have finished execution. This is safe because:
//
//       - Only threads marked as DETACHED will free their memory.
//       - The status field is atomic, preventing races and double-free.
//       - Joinable threads are never freed by the thread itself; the joiner
//       frees them.
//
// 3. This design intentionally breaks the usual Argon C API rule against
// storing
//    Argon object pointers outside the interpreter, but it is safe here because
//    the memory is uncollectable and thread access is carefully synchronized.
//
// ⚠️ Future maintainers: Do not modify this memory or state handling unless you
// fully understand the interaction between threads, atomic state, and the GC.

#include "Argon.h"
#include "thread.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum thread_state { UNCHANGED, JOINED, DETACHED } allocation_status;

struct thread_arg {
  ArgonObject *target;
  ArgonError *err;
  ArgonNativeAPI *api;
  mt_thread_t thread;
  atomic_int status;
  atomic_int finished;
  atomic_int freed;
};

void *thread_fn(void *arg) {
  struct thread_arg *args = (struct thread_arg *)arg;
  args->api->register_thread();
  ArgonObject *registers;

  ArgonState *state = args->api->new_state(&registers);

  args->api->call(args->target, 0, NULL, NULL, args->err, state);
  int status = atomic_load(&args->status);
  atomic_store(&args->finished, 1);

  args->api->unregister_thread();

  int expected = 0;
  if (status == DETACHED &&
      atomic_compare_exchange_strong(&args->freed, &expected, 1)) {
    args->api->free(arg);
  }
  
  return NULL;
}

ARGON_FUNCTION(Thread, {
  if (api->fix_to_arg_size(2, argc, err)) {
    return api->ARGON_NULL;
  }

  ArgonObject *GC_managed_args_object =
      api->create_argon_buffer(sizeof(struct thread_arg *));
  struct buffer GC_managed_args_buffer =
      api->argon_buffer_to_buffer(GC_managed_args_object, err);

  struct thread_arg **gc_args_ptr = GC_managed_args_buffer.data;

  struct thread_arg *gc_args = api->malloc(sizeof(struct thread_arg));

  *gc_args_ptr = gc_args;

  ArgonError *err_obj = api->err_object_to_err(argv[1], err);

  if (api->is_error(err))
    return api->ARGON_NULL;

  gc_args->target = argv[0];
  gc_args->api = api;
  gc_args->err = err_obj;
  atomic_init(&gc_args->status, UNCHANGED);
  atomic_init(&gc_args->finished, 0);
  atomic_init(&gc_args->freed, 0);
  if (mt_thread_start(&gc_args->thread, thread_fn, gc_args) != 0) {
    return api->throw_argon_error(err, api->RuntimeError,
                                  "Failed to create thread");
  }
  return GC_managed_args_object;
})

ARGON_FUNCTION(Join, {
  if (api->fix_to_arg_size(2, argc, err)) {
    return api->ARGON_NULL;
  }

  ArgonObject *thread_object = argv[0];

  /* Convert Argon buffer → C buffer */
  struct buffer buf = api->argon_buffer_to_buffer(thread_object, err);
  if (api->is_error(err)) {
    return api->ARGON_NULL;
  }

  if (buf.size != sizeof(struct thread_arg *)) {
    return api->throw_argon_error(err, api->TypeError, "Invalid Thread object");
  }

  struct thread_arg **thread_ptr = buf.data;

  struct thread_arg *thread = *thread_ptr;

  int expected = UNCHANGED;
  if (atomic_compare_exchange_strong(&thread->status, &expected, JOINED)) {
    mt_thread_join(&thread->thread);
    /* Block until thread exits */
    api->set_err(argv[1], err);
    int expected = 0;
    if (atomic_compare_exchange_strong(&thread->freed, &expected, 1)) {
      api->free(thread);
    }
    return api->ARGON_NULL;
  }

  return api->throw_argon_error(err, api->RuntimeError,
                                "Thread already joined or detached.");
})

ARGON_FUNCTION(Detach, {
  if (api->fix_to_arg_size(1, argc, err)) {
    return api->ARGON_NULL;
  }

  ArgonObject *thread_object = argv[0];

  /* Convert Argon buffer → C buffer */
  struct buffer buf = api->argon_buffer_to_buffer(thread_object, err);
  if (api->is_error(err)) {
    return api->ARGON_NULL;
  }

  if (buf.size != sizeof(struct thread_arg *)) {
    return api->throw_argon_error(err, api->TypeError, "Invalid Thread object");
  }

  struct thread_arg **thread_ptr = buf.data;

  struct thread_arg *thread = *thread_ptr;

  if (atomic_load(&thread->finished)) {
    int expected = 0;
    if (atomic_compare_exchange_strong(&thread->freed, &expected, 1)) {
      api->free(thread);
    }
    return api->ARGON_NULL;
  }
  int expected = UNCHANGED;
  if (atomic_compare_exchange_strong(&thread->status, &expected, DETACHED)) {
    mt_thread_detach(&thread->thread);
    return api->ARGON_NULL;
  }

  return api->throw_argon_error(err, api->RuntimeError,
                                "Thread already joined or detached.");
})

ARGON_FUNCTION(Err_object, {
  if (api->fix_to_arg_size(0, argc, err)) {
    return api->ARGON_NULL;
  }

  return api->create_err_object();
})

ARGON_FUNCTION(Get_thread_id, {
  if (api->fix_to_arg_size(0, argc, err)) {
    return api->ARGON_NULL;
  }

  return api->i64_to_argon(mt_thread_current_id());
})

/* Locks: a buffer holding a pointer to a mutex. Locks live as long as the
   program (they are small and normally created once), so they are never
   destroyed. */
static mt_mutex_t *lock_from(ArgonNativeAPI *api, ArgonObject *object,
                             ArgonError *err) {
  struct buffer buf = api->argon_buffer_to_buffer(object, err);
  if (api->is_error(err))
    return NULL;
  if (buf.size != sizeof(mt_mutex_t *)) {
    api->throw_argon_error(err, api->TypeError, "Invalid Lock object");
    return NULL;
  }
  return *(mt_mutex_t **)buf.data;
}

ARGON_FUNCTION(Lock_create, {
  (void)argv;
  (void)state;
  if (api->fix_to_arg_size(0, argc, err))
    return api->ARGON_NULL;
  mt_mutex_t *mutex = mt_mutex_create();
  if (!mutex)
    return api->throw_argon_error(err, api->RuntimeError,
                                  "Failed to create lock");
  ArgonObject *object = api->create_argon_buffer(sizeof(mt_mutex_t *));
  struct buffer buf = api->argon_buffer_to_buffer(object, err);
  if (api->is_error(err))
    return api->ARGON_NULL;
  memcpy(buf.data, &mutex, sizeof(mutex));
  return object;
})

ARGON_FUNCTION(Lock_acquire, {
  (void)state;
  if (api->fix_to_arg_size(1, argc, err))
    return api->ARGON_NULL;
  mt_mutex_t *mutex = lock_from(api, argv[0], err);
  if (!mutex)
    return api->ARGON_NULL;
  mt_mutex_lock(mutex);
  return api->ARGON_NULL;
})

ARGON_FUNCTION(Lock_release, {
  (void)state;
  if (api->fix_to_arg_size(1, argc, err))
    return api->ARGON_NULL;
  mt_mutex_t *mutex = lock_from(api, argv[0], err);
  if (!mutex)
    return api->ARGON_NULL;
  mt_mutex_unlock(mutex);
  return api->ARGON_NULL;
})

INIT_ARGON_MODULE({
  REGISTER_ARGON_FUNCTION(Lock_create)
  REGISTER_ARGON_FUNCTION(Lock_acquire)
  REGISTER_ARGON_FUNCTION(Lock_release)
  REGISTER_ARGON_FUNCTION(Thread)
  REGISTER_ARGON_FUNCTION(Join)
  REGISTER_ARGON_FUNCTION(Detach)
  REGISTER_ARGON_FUNCTION(Err_object)
  REGISTER_ARGON_FUNCTION(Get_thread_id)
})