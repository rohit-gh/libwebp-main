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

#ifndef WEBP_UTILS_THREAD_POOL_H_
#define WEBP_UTILS_THREAD_POOL_H_

#ifdef HAVE_CONFIG_H
#include "src/webp/config.h"
#endif

#include "src/utils/thread_utils.h"

#ifdef __cplusplus
extern "C" {
#endif

// Opaque struct representing a thread pool
typedef struct WebPThreadPool WebPThreadPool;

// Create a thread pool with the specified number of threads.
// Returns NULL on error or if num_threads <= 0.
WebPThreadPool* WebPThreadPoolCreate(int num_threads);

// Enqueue a task to be executed by the thread pool.
// Returns 1 on success, 0 on failure (e.g., queue full).
int WebPThreadPoolEnqueue(WebPThreadPool* const pool, WebPWorkerHook hook,
                          void* data1, void* data2);

// Wait for all currently enqueued tasks to complete.
// Returns 1 if all tasks completed successfully, 0 if any task failed.
int WebPThreadPoolSync(WebPThreadPool* const pool);

// Wait for all tasks to complete and destroy the thread pool.
void WebPThreadPoolDestroy(WebPThreadPool* const pool);

#ifdef __cplusplus
}    // extern "C"
#endif

#endif  // WEBP_UTILS_THREAD_POOL_H_
