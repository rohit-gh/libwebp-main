// Copyright 2024 Google Inc. All Rights Reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the COPYING file in the root of the source
// tree. An additional intellectual property rights grant can be found
// in the file PATENTS. All contributing project authors may
// be found in the AUTHORS file in the root of the source tree.
// -----------------------------------------------------------------------------
//
// Thread pool utility
//

#include "src/utils/thread_pool.h"

#include <assert.h>
#include <stdlib.h>

#include "src/utils/utils.h"

#ifdef WEBP_USE_THREAD

#if defined(_WIN32)
#include <windows.h>
#include <process.h>

typedef HANDLE pthread_t;
typedef SRWLOCK pthread_mutex_t;
typedef CONDITION_VARIABLE pthread_cond_t;

#define THREADFN unsigned int __stdcall
#define THREAD_RETURN(val) (unsigned int)((DWORD_PTR)val)

#ifndef WINAPI_FAMILY_PARTITION
#define WINAPI_PARTITION_DESKTOP 1
#define WINAPI_FAMILY_PARTITION(x) x
#endif

#if !WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP)
#define USE_CREATE_THREAD
#endif

static int thread_create(pthread_t* const thread,
                         unsigned int(__stdcall* start)(void*), void* arg) {
#ifdef USE_CREATE_THREAD
  *thread = CreateThread(NULL, 0, start, arg, 0, NULL);
#else
  *thread = (pthread_t)_beginthreadex(NULL, 0, start, arg, 0, NULL);
#endif
  if (*thread == NULL) return 1;
  SetThreadPriority(*thread, THREAD_PRIORITY_ABOVE_NORMAL);
  return 0;
}

static int thread_join(pthread_t thread) {
  return (WaitForSingleObject(thread, INFINITE) != WAIT_OBJECT_0 ||
          CloseHandle(thread) == 0);
}

static void mutex_init(pthread_mutex_t* const mutex) {
  InitializeSRWLock(mutex);
}
static void mutex_lock(pthread_mutex_t* const mutex) {
  AcquireSRWLockExclusive(mutex);
}
static void mutex_unlock(pthread_mutex_t* const mutex) {
  ReleaseSRWLockExclusive(mutex);
}
static void mutex_destroy(pthread_mutex_t* const mutex) { (void)mutex; }

static void cond_init(pthread_cond_t* const condition) {
  InitializeConditionVariable(condition);
}
static void cond_signal(pthread_cond_t* const condition) {
  WakeConditionVariable(condition);
}
static void cond_broadcast(pthread_cond_t* const condition) {
  WakeAllConditionVariable(condition);
}
static void cond_wait(pthread_cond_t* const condition,
                      pthread_mutex_t* const mutex) {
  SleepConditionVariableSRW(condition, mutex, INFINITE, 0);
}
static void cond_destroy(pthread_cond_t* const condition) { (void)condition; }

#else  // !_WIN32

#include <pthread.h>

#define THREADFN void*
#define THREAD_RETURN(val) val

static int thread_create(pthread_t* const thread, void* (*start)(void*),
                         void* arg) {
  return pthread_create(thread, NULL, start, arg);
}
static int thread_join(pthread_t thread) {
  return pthread_join(thread, NULL);
}

static void mutex_init(pthread_mutex_t* const mutex) {
  pthread_mutex_init(mutex, NULL);
}
static void mutex_lock(pthread_mutex_t* const mutex) {
  pthread_mutex_lock(mutex);
}
static void mutex_unlock(pthread_mutex_t* const mutex) {
  pthread_mutex_unlock(mutex);
}
static void mutex_destroy(pthread_mutex_t* const mutex) {
  pthread_mutex_destroy(mutex);
}

static void cond_init(pthread_cond_t* const condition) {
  pthread_cond_init(condition, NULL);
}
static void cond_signal(pthread_cond_t* const condition) {
  pthread_cond_signal(condition);
}
static void cond_broadcast(pthread_cond_t* const condition) {
  pthread_cond_broadcast(condition);
}
static void cond_wait(pthread_cond_t* const condition,
                      pthread_mutex_t* const mutex) {
  pthread_cond_wait(condition, mutex);
}
static void cond_destroy(pthread_cond_t* const condition) {
  pthread_cond_destroy(condition);
}

#endif  // _WIN32

#define MAX_TASKS 2048

typedef struct {
  WebPWorkerHook hook;
  void* data1;
  void* data2;
} Task;

struct WebPThreadPool {
  pthread_mutex_t mutex;
  pthread_cond_t cond_not_empty;
  pthread_cond_t cond_not_full;
  pthread_cond_t cond_all_done;
  
  pthread_t* threads;
  int num_threads;
  int shutdown;
  
  Task tasks[MAX_TASKS];
  int queue_head;
  int queue_tail;
  int queue_count;
  
  int active_tasks;
  int had_error;
};

static THREADFN WorkerThreadLoop(void* arg) {
  WebPThreadPool* const pool = (WebPThreadPool*)arg;
  
  while (1) {
    Task task;
    
    mutex_lock(&pool->mutex);
    while (pool->queue_count == 0 && !pool->shutdown) {
      cond_wait(&pool->cond_not_empty, &pool->mutex);
    }
    
    if (pool->shutdown && pool->queue_count == 0) {
      mutex_unlock(&pool->mutex);
      break;
    }
    
    task = pool->tasks[pool->queue_head];
    pool->queue_head = (pool->queue_head + 1) % MAX_TASKS;
    pool->queue_count--;
    pool->active_tasks++;
    
    cond_signal(&pool->cond_not_full);
    mutex_unlock(&pool->mutex);
    
    // Execute task
    if (task.hook != NULL) {
      if (!task.hook(task.data1, task.data2)) {
        mutex_lock(&pool->mutex);
        pool->had_error = 1;
        mutex_unlock(&pool->mutex);
      }
    }
    
    mutex_lock(&pool->mutex);
    pool->active_tasks--;
    if (pool->queue_count == 0 && pool->active_tasks == 0) {
      cond_broadcast(&pool->cond_all_done);
    }
    mutex_unlock(&pool->mutex);
  }
  
  return THREAD_RETURN(NULL);
}

WebPThreadPool* WebPThreadPoolCreate(int num_threads) {
  int i;
  WebPThreadPool* pool;
  
  if (num_threads <= 0) return NULL;
  
  pool = (WebPThreadPool*)WebPSafeCalloc(1, sizeof(WebPThreadPool));
  if (pool == NULL) return NULL;
  
  pool->threads = (pthread_t*)WebPSafeCalloc(num_threads, sizeof(pthread_t));
  if (pool->threads == NULL) {
    WebPSafeFree(pool);
    return NULL;
  }
  
  pool->num_threads = num_threads;
  pool->shutdown = 0;
  pool->queue_head = 0;
  pool->queue_tail = 0;
  pool->queue_count = 0;
  pool->active_tasks = 0;
  pool->had_error = 0;
  
  mutex_init(&pool->mutex);
  cond_init(&pool->cond_not_empty);
  cond_init(&pool->cond_not_full);
  cond_init(&pool->cond_all_done);
  
  for (i = 0; i < num_threads; ++i) {
    if (thread_create(&pool->threads[i], WorkerThreadLoop, pool) != 0) {
      // Handle partial creation failure
      mutex_lock(&pool->mutex);
      pool->shutdown = 1;
      mutex_unlock(&pool->mutex);
      cond_broadcast(&pool->cond_not_empty);
      while (--i >= 0) {
        thread_join(pool->threads[i]);
      }
      WebPSafeFree(pool->threads);
      WebPSafeFree(pool);
      return NULL;
    }
  }
  
  return pool;
}

int WebPThreadPoolEnqueue(WebPThreadPool* const pool, WebPWorkerHook hook,
                          void* data1, void* data2) {
  if (pool == NULL || hook == NULL) return 0;
  
  mutex_lock(&pool->mutex);
  
  while (pool->queue_count == MAX_TASKS && !pool->shutdown) {
    cond_wait(&pool->cond_not_full, &pool->mutex);
  }
  
  if (pool->shutdown) {
    mutex_unlock(&pool->mutex);
    return 0;
  }
  
  pool->tasks[pool->queue_tail].hook = hook;
  pool->tasks[pool->queue_tail].data1 = data1;
  pool->tasks[pool->queue_tail].data2 = data2;
  pool->queue_tail = (pool->queue_tail + 1) % MAX_TASKS;
  pool->queue_count++;
  
  cond_signal(&pool->cond_not_empty);
  mutex_unlock(&pool->mutex);
  
  return 1;
}

int WebPThreadPoolSync(WebPThreadPool* const pool) {
  int success;
  if (pool == NULL) return 0;
  
  mutex_lock(&pool->mutex);
  while (pool->queue_count > 0 || pool->active_tasks > 0) {
    cond_wait(&pool->cond_all_done, &pool->mutex);
  }
  success = !pool->had_error;
  pool->had_error = 0; // reset for next batch
  mutex_unlock(&pool->mutex);
  
  return success;
}

void WebPThreadPoolDestroy(WebPThreadPool* const pool) {
  int i;
  if (pool == NULL) return;
  
  mutex_lock(&pool->mutex);
  pool->shutdown = 1;
  cond_broadcast(&pool->cond_not_empty);
  mutex_unlock(&pool->mutex);
  
  for (i = 0; i < pool->num_threads; ++i) {
    thread_join(pool->threads[i]);
  }
  
  mutex_destroy(&pool->mutex);
  cond_destroy(&pool->cond_not_empty);
  cond_destroy(&pool->cond_not_full);
  cond_destroy(&pool->cond_all_done);
  
  WebPSafeFree(pool->threads);
  WebPSafeFree(pool);
}

#else  // !WEBP_USE_THREAD

struct WebPThreadPool {
  int had_error;
};

WebPThreadPool* WebPThreadPoolCreate(int num_threads) {
  WebPThreadPool* pool;
  (void)num_threads;
  pool = (WebPThreadPool*)WebPSafeCalloc(1, sizeof(WebPThreadPool));
  return pool;
}

int WebPThreadPoolEnqueue(WebPThreadPool* const pool, WebPWorkerHook hook,
                          void* data1, void* data2) {
  if (pool == NULL || hook == NULL) return 0;
  // Execute sequentially
  if (!hook(data1, data2)) {
    pool->had_error = 1;
  }
  return 1;
}

int WebPThreadPoolSync(WebPThreadPool* const pool) {
  int success;
  if (pool == NULL) return 0;
  success = !pool->had_error;
  pool->had_error = 0;
  return success;
}

void WebPThreadPoolDestroy(WebPThreadPool* const pool) {
  if (pool == NULL) return;
  WebPSafeFree(pool);
}

#endif  // WEBP_USE_THREAD
