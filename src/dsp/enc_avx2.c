// Copyright 2024 Google Inc. All Rights Reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the COPYING file in the root of the source
// tree. An additional intellectual property rights grant can be found
// in the file PATENTS. All contributing project authors may
// be found in the AUTHORS file in the root of the source tree.
// -----------------------------------------------------------------------------
//
// AVX2 version of speed-critical encoding functions.

#include "src/dsp/dsp.h"

#if defined(WEBP_USE_AVX2)

#include <assert.h>
#include <immintrin.h>
#include <stdlib.h>
#include <string.h>

#include "src/enc/vp8i_enc.h"

//------------------------------------------------------------------------------
// SSE metrics

static WEBP_INLINE void SubtractAndAccumulate_AVX2(const __m256i a,
                                                   const __m256i b,
                                                   __m256i* const sum) {
  const __m256i a_b = _mm256_subs_epu8(a, b);
  const __m256i b_a = _mm256_subs_epu8(b, a);
  const __m256i abs_a_b = _mm256_or_si256(a_b, b_a);
  const __m256i zero = _mm256_setzero_si256();
  const __m256i C0 = _mm256_unpacklo_epi8(abs_a_b, zero);
  const __m256i C1 = _mm256_unpackhi_epi8(abs_a_b, zero);
  const __m256i sum1 = _mm256_madd_epi16(C0, C0);
  const __m256i sum2 = _mm256_madd_epi16(C1, C1);
  *sum = _mm256_add_epi32(sum1, sum2);
}

static int SSE16x16_AVX2(const uint8_t* WEBP_RESTRICT a,
                         const uint8_t* WEBP_RESTRICT b) {
  __m256i sum = _mm256_setzero_si256();
  int32_t tmp[8];
  int i;
  for (i = 0; i < 16; i += 2) {
    const __m128i a0 = _mm_loadu_si128((const __m128i*)&a[BPS * 0]);
    const __m128i a1 = _mm_loadu_si128((const __m128i*)&a[BPS * 1]);
    const __m128i b0 = _mm_loadu_si128((const __m128i*)&b[BPS * 0]);
    const __m128i b1 = _mm_loadu_si128((const __m128i*)&b[BPS * 1]);
    const __m256i a01 = _mm256_inserti128_si256(_mm256_castsi128_si256(a0), a1, 1);
    const __m256i b01 = _mm256_inserti128_si256(_mm256_castsi128_si256(b0), b1, 1);
    __m256i sum1;
    SubtractAndAccumulate_AVX2(a01, b01, &sum1);
    sum = _mm256_add_epi32(sum, sum1);
    a += 2 * BPS;
    b += 2 * BPS;
  }
  _mm256_storeu_si256((__m256i*)tmp, sum);
  return (tmp[7] + tmp[6] + tmp[5] + tmp[4] + tmp[3] + tmp[2] + tmp[1] + tmp[0]);
}

static int SSE16x8_AVX2(const uint8_t* WEBP_RESTRICT a,
                        const uint8_t* WEBP_RESTRICT b) {
  __m256i sum = _mm256_setzero_si256();
  int32_t tmp[8];
  int i;
  for (i = 0; i < 8; i += 2) {
    const __m128i a0 = _mm_loadu_si128((const __m128i*)&a[BPS * 0]);
    const __m128i a1 = _mm_loadu_si128((const __m128i*)&a[BPS * 1]);
    const __m128i b0 = _mm_loadu_si128((const __m128i*)&b[BPS * 0]);
    const __m128i b1 = _mm_loadu_si128((const __m128i*)&b[BPS * 1]);
    const __m256i a01 = _mm256_inserti128_si256(_mm256_castsi128_si256(a0), a1, 1);
    const __m256i b01 = _mm256_inserti128_si256(_mm256_castsi128_si256(b0), b1, 1);
    __m256i sum1;
    SubtractAndAccumulate_AVX2(a01, b01, &sum1);
    sum = _mm256_add_epi32(sum, sum1);
    a += 2 * BPS;
    b += 2 * BPS;
  }
  _mm256_storeu_si256((__m256i*)tmp, sum);
  return (tmp[7] + tmp[6] + tmp[5] + tmp[4] + tmp[3] + tmp[2] + tmp[1] + tmp[0]);
}

static int SSE8x8_AVX2(const uint8_t* WEBP_RESTRICT a,
                       const uint8_t* WEBP_RESTRICT b) {
  __m256i sum = _mm256_setzero_si256();
  int32_t tmp[8];
  int i;
  for (i = 0; i < 8; i += 4) {
    const __m128i a01 = _mm_unpacklo_epi64(
        _mm_loadl_epi64((const __m128i*)&a[BPS * 0]),
        _mm_loadl_epi64((const __m128i*)&a[BPS * 1]));
    const __m128i a23 = _mm_unpacklo_epi64(
        _mm_loadl_epi64((const __m128i*)&a[BPS * 2]),
        _mm_loadl_epi64((const __m128i*)&a[BPS * 3]));
    const __m128i b01 = _mm_unpacklo_epi64(
        _mm_loadl_epi64((const __m128i*)&b[BPS * 0]),
        _mm_loadl_epi64((const __m128i*)&b[BPS * 1]));
    const __m128i b23 = _mm_unpacklo_epi64(
        _mm_loadl_epi64((const __m128i*)&b[BPS * 2]),
        _mm_loadl_epi64((const __m128i*)&b[BPS * 3]));
    const __m256i a0123 = _mm256_inserti128_si256(_mm256_castsi128_si256(a01), a23, 1);
    const __m256i b0123 = _mm256_inserti128_si256(_mm256_castsi128_si256(b01), b23, 1);
    __m256i sum1;
    SubtractAndAccumulate_AVX2(a0123, b0123, &sum1);
    sum = _mm256_add_epi32(sum, sum1);
    a += 4 * BPS;
    b += 4 * BPS;
  }
  _mm256_storeu_si256((__m256i*)tmp, sum);
  return (tmp[7] + tmp[6] + tmp[5] + tmp[4] + tmp[3] + tmp[2] + tmp[1] + tmp[0]);
}

static int SSE4x4_AVX2(const uint8_t* WEBP_RESTRICT a,
                       const uint8_t* WEBP_RESTRICT b) {
  const __m128i a0 = _mm_cvtsi32_si128(*(const int32_t*)&a[BPS * 0]);
  const __m128i a1 = _mm_cvtsi32_si128(*(const int32_t*)&a[BPS * 1]);
  const __m128i a2 = _mm_cvtsi32_si128(*(const int32_t*)&a[BPS * 2]);
  const __m128i a3 = _mm_cvtsi32_si128(*(const int32_t*)&a[BPS * 3]);
  const __m128i b0 = _mm_cvtsi32_si128(*(const int32_t*)&b[BPS * 0]);
  const __m128i b1 = _mm_cvtsi32_si128(*(const int32_t*)&b[BPS * 1]);
  const __m128i b2 = _mm_cvtsi32_si128(*(const int32_t*)&b[BPS * 2]);
  const __m128i b3 = _mm_cvtsi32_si128(*(const int32_t*)&b[BPS * 3]);
  const __m128i a01 = _mm_unpacklo_epi32(a0, a1);
  const __m128i a23 = _mm_unpacklo_epi32(a2, a3);
  const __m128i b01 = _mm_unpacklo_epi32(b0, b1);
  const __m128i b23 = _mm_unpacklo_epi32(b2, b3);
  const __m128i a0123 = _mm_unpacklo_epi64(a01, a23);
  const __m128i b0123 = _mm_unpacklo_epi64(b01, b23);
  const __m128i a_b = _mm_subs_epu8(a0123, b0123);
  const __m128i b_a = _mm_subs_epu8(b0123, a0123);
  const __m128i abs_a_b = _mm_or_si128(a_b, b_a);
  const __m128i zero = _mm_setzero_si128();
  const __m128i C0 = _mm_unpacklo_epi8(abs_a_b, zero);
  const __m128i C1 = _mm_unpackhi_epi8(abs_a_b, zero);
  const __m128i sum1 = _mm_madd_epi16(C0, C0);
  const __m128i sum2 = _mm_madd_epi16(C1, C1);
  const __m128i sum3 = _mm_add_epi32(sum1, sum2);
  int32_t tmp[4];
  _mm_storeu_si128((__m128i*)tmp, sum3);
  return (tmp[3] + tmp[2] + tmp[1] + tmp[0]);
}

//------------------------------------------------------------------------------
// Transforms
static void CollectHistogram_AVX2(const uint8_t* WEBP_RESTRICT ref,
                                  const uint8_t* WEBP_RESTRICT pred,
                                  int start_block, int end_block,
                                  VP8Histogram* WEBP_RESTRICT const histo) {
  const __m256i max_coeff_thresh = _mm256_set1_epi16(MAX_COEFF_THRESH);
  const __m256i zero = _mm256_setzero_si256();
  int j;
  int distribution[MAX_COEFF_THRESH + 1] = {0};
  for (j = start_block; j < end_block; ++j) {
    int16_t out[16];
    int k;

    VP8FTransform(ref + VP8DspScan[j], pred + VP8DspScan[j], out);

    // Convert coefficients to bin (within out[]).
    {
      const __m256i out01 = _mm256_loadu_si256((__m256i*)&out[0]);
      const __m256i d01 = _mm256_sub_epi16(zero, out01);
      const __m256i abs01 = _mm256_max_epi16(out01, d01);
      const __m256i v01 = _mm256_srai_epi16(abs01, 3);
      const __m256i bin01 = _mm256_min_epi16(v01, max_coeff_thresh);
      _mm256_storeu_si256((__m256i*)&out[0], bin01);
    }

    for (k = 0; k < 16; ++k) {
      ++distribution[out[k]];
    }
  }
  VP8SetHistogramData(distribution, histo);
}

static void FTransformPass1_AVX2(const __m128i* const in01,
                                 const __m128i* const in23,
                                 __m128i* const out01, __m128i* const out32) {
  const __m128i k937 = _mm_set1_epi32(937);
  const __m128i k1812 = _mm_set1_epi32(1812);

  const __m128i k88p = _mm_set_epi16(8, 8, 8, 8, 8, 8, 8, 8);
  const __m128i k88m = _mm_set_epi16(-8, 8, -8, 8, -8, 8, -8, 8);
  const __m128i k5352_2217p =
      _mm_set_epi16(2217, 5352, 2217, 5352, 2217, 5352, 2217, 5352);
  const __m128i k5352_2217m =
      _mm_set_epi16(-5352, 2217, -5352, 2217, -5352, 2217, -5352, 2217);

  const __m128i shuf01_p = _mm_shufflehi_epi16(*in01, _MM_SHUFFLE(2, 3, 0, 1));
  const __m128i shuf23_p = _mm_shufflehi_epi16(*in23, _MM_SHUFFLE(2, 3, 0, 1));
  const __m128i s01 = _mm_unpacklo_epi64(shuf01_p, shuf23_p);
  const __m128i s32 = _mm_unpackhi_epi64(shuf01_p, shuf23_p);
  const __m128i a01 = _mm_add_epi16(s01, s32);
  const __m128i a32 = _mm_sub_epi16(s01, s32);

  const __m128i tmp0 = _mm_madd_epi16(a01, k88p);
  const __m128i tmp2 = _mm_madd_epi16(a01, k88m);
  const __m128i tmp1_1 = _mm_madd_epi16(a32, k5352_2217p);
  const __m128i tmp3_1 = _mm_madd_epi16(a32, k5352_2217m);
  const __m128i tmp1_2 = _mm_add_epi32(tmp1_1, k1812);
  const __m128i tmp3_2 = _mm_add_epi32(tmp3_1, k937);
  const __m128i tmp1 = _mm_srai_epi32(tmp1_2, 9);
  const __m128i tmp3 = _mm_srai_epi32(tmp3_2, 9);
  const __m128i s03 = _mm_packs_epi32(tmp0, tmp2);
  const __m128i s12 = _mm_packs_epi32(tmp1, tmp3);
  const __m128i s_lo = _mm_unpacklo_epi16(s03, s12);
  const __m128i s_hi = _mm_unpackhi_epi16(s03, s12);
  const __m128i v23 = _mm_unpackhi_epi32(s_lo, s_hi);
  *out01 = _mm_unpacklo_epi32(s_lo, s_hi);
  *out32 = _mm_shuffle_epi32(v23, _MM_SHUFFLE(1, 0, 3, 2));
}

static void FTransformPass2_AVX2(const __m128i* const v01,
                                 const __m128i* const v32,
                                 int16_t* WEBP_RESTRICT out) {
  const __m128i zero = _mm_setzero_si128();
  const __m128i seven = _mm_set1_epi16(7);
  const __m128i k5352_2217 =
      _mm_set_epi16(5352, 2217, 5352, 2217, 5352, 2217, 5352, 2217);
  const __m128i k2217_5352 =
      _mm_set_epi16(2217, -5352, 2217, -5352, 2217, -5352, 2217, -5352);
  const __m128i k12000_plus_one = _mm_set1_epi32(12000 + (1 << 16));
  const __m128i k51000 = _mm_set1_epi32(51000);

  const __m128i a32 = _mm_sub_epi16(*v01, *v32);
  const __m128i a22 = _mm_unpackhi_epi64(a32, a32);

  const __m128i b23 = _mm_unpacklo_epi16(a22, a32);
  const __m128i c1 = _mm_madd_epi16(b23, k5352_2217);
  const __m128i c3 = _mm_madd_epi16(b23, k2217_5352);
  const __m128i d1 = _mm_add_epi32(c1, k12000_plus_one);
  const __m128i d3 = _mm_add_epi32(c3, k51000);
  const __m128i e1 = _mm_srai_epi32(d1, 16);
  const __m128i e3 = _mm_srai_epi32(d3, 16);
  const __m128i f1 = _mm_packs_epi32(e1, e1);
  const __m128i f3 = _mm_packs_epi32(e3, e3);
  const __m128i g1 = _mm_add_epi16(f1, _mm_cmpeq_epi16(a32, zero));

  const __m128i a01 = _mm_add_epi16(*v01, *v32);
  const __m128i a01_plus_7 = _mm_add_epi16(a01, seven);
  const __m128i a11 = _mm_unpackhi_epi64(a01, a01);
  const __m128i c0 = _mm_add_epi16(a01_plus_7, a11);
  const __m128i c2 = _mm_sub_epi16(a01_plus_7, a11);
  const __m128i d0 = _mm_srai_epi16(c0, 4);
  const __m128i d2 = _mm_srai_epi16(c2, 4);

  const __m128i d0_g1 = _mm_unpacklo_epi64(d0, g1);
  const __m128i d2_f3 = _mm_unpacklo_epi64(d2, f3);
  _mm_storeu_si128((__m128i*)&out[0], d0_g1);
  _mm_storeu_si128((__m128i*)&out[8], d2_f3);
}

static void FTransform2_AVX2(const uint8_t* WEBP_RESTRICT src,
                             const uint8_t* WEBP_RESTRICT ref,
                             int16_t* WEBP_RESTRICT out) {
  const __m128i zero = _mm_setzero_si128();

  const __m128i src0 = _mm_loadl_epi64((const __m128i*)&src[0 * BPS]);
  const __m128i src1 = _mm_loadl_epi64((const __m128i*)&src[1 * BPS]);
  const __m128i src2 = _mm_loadl_epi64((const __m128i*)&src[2 * BPS]);
  const __m128i src3 = _mm_loadl_epi64((const __m128i*)&src[3 * BPS]);
  const __m128i src_0 = _mm_unpacklo_epi8(src0, zero);
  const __m128i src_1 = _mm_unpacklo_epi8(src1, zero);
  const __m128i src_2 = _mm_unpacklo_epi8(src2, zero);
  const __m128i src_3 = _mm_unpacklo_epi8(src3, zero);
  const __m128i ref0 = _mm_loadl_epi64((const __m128i*)&ref[0 * BPS]);
  const __m128i ref1 = _mm_loadl_epi64((const __m128i*)&ref[1 * BPS]);
  const __m128i ref2 = _mm_loadl_epi64((const __m128i*)&ref[2 * BPS]);
  const __m128i ref3 = _mm_loadl_epi64((const __m128i*)&ref[3 * BPS]);
  const __m128i ref_0 = _mm_unpacklo_epi8(ref0, zero);
  const __m128i ref_1 = _mm_unpacklo_epi8(ref1, zero);
  const __m128i ref_2 = _mm_unpacklo_epi8(ref2, zero);
  const __m128i ref_3 = _mm_unpacklo_epi8(ref3, zero);
  const __m128i diff0 = _mm_sub_epi16(src_0, ref_0);
  const __m128i diff1 = _mm_sub_epi16(src_1, ref_1);
  const __m128i diff2 = _mm_sub_epi16(src_2, ref_2);
  const __m128i diff3 = _mm_sub_epi16(src_3, ref_3);

  const __m128i shuf01l = _mm_unpacklo_epi32(diff0, diff1);
  const __m128i shuf23l = _mm_unpacklo_epi32(diff2, diff3);
  const __m128i shuf01h = _mm_unpackhi_epi32(diff0, diff1);
  const __m128i shuf23h = _mm_unpackhi_epi32(diff2, diff3);
  __m128i v01l, v32l;
  __m128i v01h, v32h;

  FTransformPass1_AVX2(&shuf01l, &shuf23l, &v01l, &v32l);
  FTransformPass1_AVX2(&shuf01h, &shuf23h, &v01h, &v32h);

  FTransformPass2_AVX2(&v01l, &v32l, out + 0);
  FTransformPass2_AVX2(&v01h, &v32h, out + 16);
}

static WEBP_INLINE int DoQuantizeBlock_AVX2(
    int16_t in[16], int16_t out[16],
    const uint16_t* WEBP_RESTRICT const sharpen,
    const VP8Matrix* WEBP_RESTRICT const mtx) {
  const __m128i max_coeff_2047 = _mm_set1_epi16(MAX_LEVEL);
  const __m128i zero = _mm_setzero_si128();
  __m128i coeff0, coeff8;
  __m128i out0, out8;
  __m128i packed_out;

  __m128i in0 = _mm_loadu_si128((__m128i*)&in[0]);
  __m128i in8 = _mm_loadu_si128((__m128i*)&in[8]);
  const __m128i iq0 = _mm_loadu_si128((const __m128i*)&mtx->iq[0]);
  const __m128i iq8 = _mm_loadu_si128((const __m128i*)&mtx->iq[8]);
  const __m128i q0 = _mm_loadu_si128((const __m128i*)&mtx->q[0]);
  const __m128i q8 = _mm_loadu_si128((const __m128i*)&mtx->q[8]);

  const __m128i sign0 = _mm_cmpgt_epi16(zero, in0);
  const __m128i sign8 = _mm_cmpgt_epi16(zero, in8);

  coeff0 = _mm_xor_si128(in0, sign0);
  coeff8 = _mm_xor_si128(in8, sign8);
  coeff0 = _mm_sub_epi16(coeff0, sign0);
  coeff8 = _mm_sub_epi16(coeff8, sign8);

  if (sharpen != NULL) {
    const __m128i sharpen0 = _mm_loadu_si128((const __m128i*)&sharpen[0]);
    const __m128i sharpen8 = _mm_loadu_si128((const __m128i*)&sharpen[8]);
    coeff0 = _mm_add_epi16(coeff0, sharpen0);
    coeff8 = _mm_add_epi16(coeff8, sharpen8);
  }

  {
    const __m128i coeff_iQ0H = _mm_mulhi_epu16(coeff0, iq0);
    const __m128i coeff_iQ0L = _mm_mullo_epi16(coeff0, iq0);
    const __m128i coeff_iQ8H = _mm_mulhi_epu16(coeff8, iq8);
    const __m128i coeff_iQ8L = _mm_mullo_epi16(coeff8, iq8);
    __m128i out_00 = _mm_unpacklo_epi16(coeff_iQ0L, coeff_iQ0H);
    __m128i out_04 = _mm_unpackhi_epi16(coeff_iQ0L, coeff_iQ0H);
    __m128i out_08 = _mm_unpacklo_epi16(coeff_iQ8L, coeff_iQ8H);
    __m128i out_12 = _mm_unpackhi_epi16(coeff_iQ8L, coeff_iQ8H);
    const __m128i bias_00 = _mm_loadu_si128((const __m128i*)&mtx->bias[0]);
    const __m128i bias_04 = _mm_loadu_si128((const __m128i*)&mtx->bias[4]);
    const __m128i bias_08 = _mm_loadu_si128((const __m128i*)&mtx->bias[8]);
    const __m128i bias_12 = _mm_loadu_si128((const __m128i*)&mtx->bias[12]);
    out_00 = _mm_add_epi32(out_00, bias_00);
    out_04 = _mm_add_epi32(out_04, bias_04);
    out_08 = _mm_add_epi32(out_08, bias_08);
    out_12 = _mm_add_epi32(out_12, bias_12);
    out_00 = _mm_srai_epi32(out_00, QFIX);
    out_04 = _mm_srai_epi32(out_04, QFIX);
    out_08 = _mm_srai_epi32(out_08, QFIX);
    out_12 = _mm_srai_epi32(out_12, QFIX);

    out0 = _mm_packs_epi32(out_00, out_04);
    out8 = _mm_packs_epi32(out_08, out_12);

    out0 = _mm_min_epi16(out0, max_coeff_2047);
    out8 = _mm_min_epi16(out8, max_coeff_2047);
  }

  out0 = _mm_xor_si128(out0, sign0);
  out8 = _mm_xor_si128(out8, sign8);
  out0 = _mm_sub_epi16(out0, sign0);
  out8 = _mm_sub_epi16(out8, sign8);

  in0 = _mm_mullo_epi16(out0, q0);
  in8 = _mm_mullo_epi16(out8, q8);

  _mm_storeu_si128((__m128i*)&in[0], in0);
  _mm_storeu_si128((__m128i*)&in[8], in8);

  {
    __m128i outZ0, outZ8;
    outZ0 = _mm_shufflehi_epi16(out0, _MM_SHUFFLE(2, 1, 3, 0));
    outZ0 = _mm_shuffle_epi32(outZ0, _MM_SHUFFLE(3, 1, 2, 0));
    outZ0 = _mm_shufflehi_epi16(outZ0, _MM_SHUFFLE(3, 1, 0, 2));
    outZ8 = _mm_shufflelo_epi16(out8, _MM_SHUFFLE(3, 0, 2, 1));
    outZ8 = _mm_shuffle_epi32(outZ8, _MM_SHUFFLE(3, 1, 2, 0));
    outZ8 = _mm_shufflelo_epi16(outZ8, _MM_SHUFFLE(1, 3, 2, 0));
    _mm_storeu_si128((__m128i*)&out[0], outZ0);
    _mm_storeu_si128((__m128i*)&out[8], outZ8);
    packed_out = _mm_packs_epi16(outZ0, outZ8);
  }
  {
    const int16_t outZ_12 = out[12];
    const int16_t outZ_3 = out[3];
    out[3] = outZ_12;
    out[12] = outZ_3;
  }

  return (_mm_movemask_epi8(_mm_cmpeq_epi8(packed_out, zero)) != 0xffff);
}

static int QuantizeBlock_AVX2(int16_t in[16], int16_t out[16],
                              const VP8Matrix* WEBP_RESTRICT const mtx) {
  return DoQuantizeBlock_AVX2(in, out, &mtx->sharpen[0], mtx);
}

static int QuantizeBlockWHT_AVX2(int16_t in[16], int16_t out[16],
                                 const VP8Matrix* WEBP_RESTRICT const mtx) {
  return DoQuantizeBlock_AVX2(in, out, NULL, mtx);
}

static int Quantize2Blocks_AVX2(int16_t in[32], int16_t out[32],
                                const VP8Matrix* WEBP_RESTRICT const mtx) {
  int nz;
  const uint16_t* const sharpen = &mtx->sharpen[0];
  nz = DoQuantizeBlock_AVX2(in + 0 * 16, out + 0 * 16, sharpen, mtx) << 0;
  nz |= DoQuantizeBlock_AVX2(in + 1 * 16, out + 1 * 16, sharpen, mtx) << 1;
  return nz;
}

//------------------------------------------------------------------------------
// Initialization

extern void VP8EncDspInitAVX2(void);

WEBP_TSAN_IGNORE_FUNCTION void VP8EncDspInitAVX2(void) {
  VP8SSE16x16 = SSE16x16_AVX2;
  VP8SSE16x8 = SSE16x8_AVX2;
  VP8SSE8x8 = SSE8x8_AVX2;
  VP8SSE4x4 = SSE4x4_AVX2;
  VP8CollectHistogram = CollectHistogram_AVX2;
  VP8FTransform2 = FTransform2_AVX2;
  VP8EncQuantizeBlock = QuantizeBlock_AVX2;
  VP8EncQuantize2Blocks = Quantize2Blocks_AVX2;
  VP8EncQuantizeBlockWHT = QuantizeBlockWHT_AVX2;
}

#else  // !WEBP_USE_AVX2

extern void VP8EncDspInitAVX2(void);
WEBP_TSAN_IGNORE_FUNCTION void VP8EncDspInitAVX2(void) {}

#endif  // WEBP_USE_AVX2


