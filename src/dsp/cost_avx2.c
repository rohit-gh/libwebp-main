// Copyright 2024 Google Inc. All Rights Reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the COPYING file in the root of the source
// tree. An additional intellectual property rights grant can be found
// in the file PATENTS. All contributing project authors may
// be found in the AUTHORS file in the root of the source tree.
// -----------------------------------------------------------------------------
//
// AVX2 version of cost functions

#include "src/dsp/dsp.h"

#if defined(WEBP_USE_AVX2)

#include <assert.h>
#include <immintrin.h>

#include "src/dsp/cpu.h"
#include "src/enc/cost_enc.h"
#include "src/enc/vp8i_enc.h"
#include "src/utils/utils.h"
#include "src/webp/types.h"

static void SetResidualCoeffs_AVX2(const int16_t* WEBP_RESTRICT const coeffs,
                                   VP8Residual* WEBP_RESTRICT const res) {
  const __m256i c = _mm256_loadu_si256((const __m256i*)coeffs);
  const __m256i zero = _mm256_setzero_si256();
  const __m256i m1 = _mm256_cmpeq_epi16(c, zero);
  // _mm256_movemask_epi8 gives 32 bits, 2 bits per 16-bit word.
  // We need to invert it to find non-zero elements.
  const uint32_t mask = ~((uint32_t)_mm256_movemask_epi8(m1));
  
  assert(res->first == 0 || coeffs[0] == 0);
  
  if (mask == 0) {
    res->last = -1;
  } else {
    // Each 16-bit coefficient takes 2 bits in the mask.
    // The most significant bit of the highest non-zero 16-bit value will be the
    // position of the last non-zero.
    // 31 - __builtin_clz(mask) gives the highest set bit position.
    // Divide by 2 to get the index.
    res->last = BitsLog2Floor(mask) >> 1;
  }
  res->coeffs = coeffs;
}

static int GetResidualCost_AVX2(int ctx0, const VP8Residual* const res) {
  uint8_t levels[16], ctxs[16];
  uint16_t abs_levels[16];
  int n = res->first;
  const int p0 = res->prob[n][ctx0][0];
  CostArrayPtr const costs = res->costs;
  const uint16_t* t = costs[n][ctx0];
  int cost = (ctx0 == 0) ? VP8BitCost(1, p0) : 0;

  if (res->last < 0) {
    return VP8BitCost(0, p0);
  }

  {  // precompute clamped levels and contexts
    const __m256i zero = _mm256_setzero_si256();
    const __m256i kCst2 = _mm256_set1_epi16(2);
    const __m256i kCst67 = _mm256_set1_epi16(MAX_VARIABLE_LEVEL);
    const __m256i c = _mm256_loadu_si256((const __m256i*)&res->coeffs[0]);
    const __m256i D = _mm256_sub_epi16(zero, c);
    const __m256i E = _mm256_max_epi16(c, D);  // abs(v), 16b
    const __m256i G = _mm256_min_epu16(E, kCst2);   // context = 0,1,2
    const __m256i H = _mm256_min_epu16(E, kCst67);  // clamp_level in [0..67]

    // Pack down to 8 bits for ctxs and levels
    // _mm256_packus_epi16 packs 16-bit integers to 8-bit integers,
    // but the output is interleaved (lower 64-bits of lane 0, lower 64-bits of lane 1).
    // Instead of shuffling, we can just extract them as 16-bit since they fit anyway,
    // but the SSE2 version packed them to save cache/registers. Let's just store as 16-bit
    // or pack to 128-bit using permute.
    // _mm256_packus_epi16 is fine if we use vpermq to fix the order.
    // But since it's just 16 elements, storing as 16-bit is fine.
    
    // Let's pack to 128-bit (16 bytes)
    const __m256i G_pack = _mm256_packus_epi16(G, G);
    const __m256i H_pack = _mm256_packus_epi16(H, H);
    // G_pack is [G0..G3, G8..G11, G0..G3, G8..G11] inside lanes? 
    // _mm256_packus_epi16:
    // dst[0:63] = pack(a[0:127], b[0:127])
    // dst[64:127] = pack(a[128:255], b[128:255])
    
    // Instead of packing and fixing, we can extract 128-bit lanes and pack with SSE:
    const __m128i G_lo = _mm256_castsi256_si128(G);
    const __m128i G_hi = _mm256_extracti128_si256(G, 1);
    const __m128i G_8b = _mm_packus_epi16(G_lo, G_hi);
    
    const __m128i H_lo = _mm256_castsi256_si128(H);
    const __m128i H_hi = _mm256_extracti128_si256(H, 1);
    const __m128i H_8b = _mm_packus_epi16(H_lo, H_hi);

    _mm_storeu_si128((__m128i*)&ctxs[0], G_8b);
    _mm_storeu_si128((__m128i*)&levels[0], H_8b);
    _mm256_storeu_si256((__m256i*)&abs_levels[0], E);
  }
  for (; n < res->last; ++n) {
    const int ctx = ctxs[n];
    const int level = levels[n];
    const int flevel = abs_levels[n];
    cost += VP8LevelFixedCosts[flevel] + t[level];
    t = costs[n + 1][ctx];
  }
  {
    const int level = levels[n];
    const int flevel = abs_levels[n];
    assert(flevel != 0);
    cost += VP8LevelFixedCosts[flevel] + t[level];
    if (n < 15) {
      const int b = VP8EncBands[n + 1];
      const int ctx = ctxs[n];
      const int last_p0 = res->prob[b][ctx][0];
      cost += VP8BitCost(0, last_p0);
    }
  }
  return cost;
}

//------------------------------------------------------------------------------
// Entry point

extern void VP8EncDspCostInitAVX2(void);

WEBP_TSAN_IGNORE_FUNCTION void VP8EncDspCostInitAVX2(void) {
  VP8SetResidualCoeffs = SetResidualCoeffs_AVX2;
  VP8GetResidualCost = GetResidualCost_AVX2;
}

#else  // !WEBP_USE_AVX2

extern void VP8EncDspCostInitAVX2(void);
WEBP_TSAN_IGNORE_FUNCTION void VP8EncDspCostInitAVX2(void) {}

#endif  // WEBP_USE_AVX2
