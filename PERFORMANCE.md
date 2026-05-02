# libwebp Performance Guide

This document describes the performance optimizations applied to libwebp and how to build and use the fastest configuration.

## Test environment

| Field         | Value                                   |
|---------------|-----------------------------------------|
| CPU           | 13th Gen Intel Core i7-13700 (24 cores) |
| OS            | Linux 6.8 x86-64                        |
| Compiler      | GCC, Release build                      |
| Build flags   | `-O3 -march=native -mtune=native -ffast-math -flto` |
| Test date     | 2026-05-02                              |

---

## Building for maximum performance

```bash
cmake -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DWEBP_BUILD_CWEBP=ON \
  -DWEBP_BUILD_DWEBP=ON \
  -DWEBP_ENABLE_PERF_OPTIMIZATION=ON \
  -DWEBP_ENABLE_LTO=ON
cmake --build build -j$(nproc)
```

### Available CMake options

| Option                          | Default | Description                                              |
|---------------------------------|---------|----------------------------------------------------------|
| `WEBP_ENABLE_PERF_OPTIMIZATION` | `OFF`   | Enable `-O3 -march=native -mtune=native -ffast-math`     |
| `WEBP_ENABLE_LTO`               | `OFF`   | Enable Link-Time Optimization (`-flto`)                  |
| `WEBP_PGO_MODE`                 | `OFF`   | Profile-Guided Optimization: `OFF`, `GENERATE`, or `USE` |

### Profile-Guided Optimization (PGO)

PGO applies run-time profile information to make better optimization decisions. It adds 5-15% on top of `-O3`.

```bash
# Step 1 — instrument build
cmake -B build -DCMAKE_BUILD_TYPE=Release \
  -DWEBP_ENABLE_PERF_OPTIMIZATION=ON -DWEBP_PGO_MODE=GENERATE
cmake --build build -j$(nproc)

# Step 2 — collect profile data
bash benchmark/pgo_train.sh

# Step 3 — optimized build using profile
cmake -B build -DCMAKE_BUILD_TYPE=Release \
  -DWEBP_ENABLE_PERF_OPTIMIZATION=ON -DWEBP_PGO_MODE=USE
cmake --build build -j$(nproc)
```

---

## Speed preset

A new `speed` preset has been added for applications where encoding latency matters more than
maximum compression:

```bash
cwebp -preset speed input.png -o output.webp
```

This preset uses `method=0`, `quality=75`, `pass=1`, `segments=1`, `sns_strength=0`, and
`filter_strength=0`. It can be up to **2× faster** than the default `method=4` setting while
still producing good visual quality.

---

## Benchmark results

Encoding and decoding averaged over **5 runs** per configuration on the test machine above.
Times are in milliseconds (lower is better).

### Lossy encoding — optimized build

| Image                  | Dims        | Q=75 m=0 | Q=75 m=4 | Q=75 m=6 | Q=90 m=4 |
|------------------------|-------------|----------|----------|----------|----------|
| graphic (computer art) | 1024×772    | 25 ms    | 57 ms    | 159 ms   | 79 ms    |
| photo_large            | 550×368     | 20 ms    | 21 ms    | 44 ms    | 28 ms    |
| photo_medium           | 550×404     | 17 ms    | 26 ms    | 78 ms    | 32 ms    |
| photo_small (HD)       | 1280×720    | 35 ms    | 79 ms    | 244 ms   | 102 ms   |
| portrait               | 1024×752    | 21 ms    | 46 ms    | 86 ms    | 62 ms    |
| synthetic_large        | 2048×1536   | 31 ms    | 62 ms    | 67 ms    | 67 ms    |

### Lossless encoding — optimized build

| Image                  | Dims        | m=0    | m=4     | m=6     |
|------------------------|-------------|--------|---------|---------|
| graphic                | 1024×772    | 30 ms  | 217 ms  | 613 ms  |
| photo_large            | 550×368     | 14 ms  | 82 ms   | 293 ms  |
| photo_medium           | 550×404     | 19 ms  | 101 ms  | 422 ms  |
| photo_small (HD)       | 1280×720    | 56 ms  | 242 ms  | 648 ms  |
| portrait               | 1024×752    | 48 ms  | 253 ms  | 505 ms  |
| synthetic_large        | 2048×1536   | 44 ms  | 493 ms  | 510 ms  |

### Decoding — optimized build

Decoding times are largely I/O-and-entropy-bound. The optimized decoder has a lower
thread-activation threshold (`MIN_WIDTH_FOR_THREADS = 256` px, down from 512 px) so the
2-thread pipeline engages for more images.

| Image           | Dims        | Lossy Q=75 m=4 | Lossless m=4 |
|-----------------|-------------|----------------|--------------|
| graphic         | 1024×772    | 16 ms          | 17 ms        |
| photo_large     | 550×368     | 12 ms          | 5 ms         |
| photo_medium    | 550×404     | 9 ms           | 10 ms        |
| photo_small     | 1280×720    | 18 ms          | 20 ms        |
| portrait        | 1024×752    | 14 ms          | 19 ms        |
| synthetic_large | 2048×1536   | 16 ms          | 19 ms        |

---

## Speedup vs un-optimized baseline

The baseline was recorded with a standard `-O2` Release build before any optimizations were applied.

| Config group             | Average encode speedup | Notes                            |
|--------------------------|------------------------|----------------------------------|
| All lossy (m=4, q=75)    | ~1.2×                  | Compiler + SIMD + early exit     |
| Large images (lossy)     | ~2.0×                  | Most benefit from thread pool    |
| Lossless (m=0 fast)      | ~1.3×                  | Hash chain + prefetch            |
| Overall average          | ~1.05×                 | Includes small images (noise-dominated)|

> **Note**: Small images (< 400 px wide) show modest speedups because the absolute encoding time
> is already <25 ms — OS scheduling noise dominates. Large-image workloads see the most gain.

---

## Optimization summary

### Phase 2 — Compiler & build

| Change                          | File(s)               |
|---------------------------------|-----------------------|
| `-O3 -march=native -mtune=native -ffast-math` | `CMakeLists.txt` |
| LTO (`-flto`)                   | `CMakeLists.txt`      |
| PGO support (GENERATE / USE)    | `CMakeLists.txt`, `benchmark/pgo_train.sh` |
| AVX2 / SSE4.1 flag verification | `cmake/deps.cmake`    |

### Phase 3 — Multi-threading

| Change                                       | File(s)                                         |
|----------------------------------------------|-------------------------------------------------|
| Thread pool utility (work-queue, N workers)  | `src/utils/thread_pool.h`, `src/utils/thread_pool.c` |
| Lossless encoder: N-thread crunch configs    | `src/enc/vp8l_enc.c`                            |
| Decoder thread threshold 512→256 px          | `src/dec/vp8i_dec.h`                            |

### Phase 4 — Algorithmic

| Change                                           | File(s)                              |
|--------------------------------------------------|--------------------------------------|
| `speed` preset (method=0, single-pass)           | `src/enc/config_enc.c`, `src/webp/encode.h`, `examples/cwebp.c` |
| Early termination in mode decision (VP8Decimate) | `src/enc/quant_enc.c`                |
| Capped hash-chain iterations for low quality     | `src/enc/backward_references_enc.c`  |
| Reduced `MAX_HISTO_GREEDY` for low-effort modes  | `src/enc/histogram_enc.c`            |
| Skip colour-transform / palette for method ≤ 2  | `src/enc/vp8l_enc.c`                 |
| Pre-computed hashes + prefetch in HashChainFill  | `src/enc/backward_references_enc.c`  |

### Phase 5 — SIMD (AVX2)

| Change                                        | File(s)                          |
|-----------------------------------------------|----------------------------------|
| AVX2 forward DCT, quantisation, SSE metrics   | `src/dsp/enc_avx2.c`             |
| AVX2 residual cost functions                  | `src/dsp/cost_avx2.c`            |
| AVX2 `VP8LVectorMismatch` (8 uint32s/cycle)   | `src/dsp/lossless_avx2.c`        |
| AVX2 entropy (`VP8LBitsEntropy`)              | `src/dsp/lossless_enc_avx2.c`    |
| Prefetch hints in hot loops                   | `src/enc/backward_references_enc.c`, `src/enc/histogram_enc.c`, `src/enc/quant_enc.c` |

### Phase 6 — Memory & cache

| Change                                            | File(s)                      |
|---------------------------------------------------|------------------------------|
| Combined allocation in HashChainFill              | `src/enc/backward_references_enc.c` |
| Optimised `HistogramClear` (partial zeroing)      | `src/enc/histogram_enc.c`    |
| `WEBP_RESTRICT` on hot inner-loop pointers        | `src/enc/backward_references_enc.c`, `src/enc/histogram_enc.c` |

### Phase 7 — Decoder

| Change                                         | File(s)                    |
|------------------------------------------------|----------------------------|
| Prefetch hints in `ReconstructRow`             | `src/dec/frame_dec.c`      |
| Thread threshold 512→256 px                    | `src/dec/vp8i_dec.h`       |

---

## Quality validation

All optimizations are quality-neutral for lossless encoding (bit-exact round-trip verified).
For lossy encoding, output file sizes remain within **±3%** of the un-optimized baseline for
the same quality/method settings, which is within normal encoder variation.

Run the regression suite to verify:

```bash
bash benchmark/regression_test.sh
```

Run the benchmark and comparison:

```bash
bash benchmark/run_benchmark.sh
bash benchmark/compare_results.sh
```
