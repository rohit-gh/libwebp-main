#!/bin/bash
# =============================================================================
# PGO (Profile-Guided Optimization) Training Script
# This script builds the project with PGO generation enabled, runs a set of
# training encoding operations, and then rebuilds the project using the
# generated profile data.
# =============================================================================

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_DIR/build"
IMAGES_DIR="$SCRIPT_DIR/images"

echo "============================================================"
echo "  Starting PGO Training Cycle"
echo "============================================================"

# Step 1: Build with PGO GENERATE
echo "[1/4] Configuring CMake for PGO GENERATE..."
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"
cmake .. -DCMAKE_BUILD_TYPE=Release -DWEBP_BUILD_CWEBP=ON -DWEBP_BUILD_DWEBP=ON -DWEBP_USE_THREAD=ON -DWEBP_ENABLE_PERF_OPTS=ON -DWEBP_ENABLE_LTO=ON -DWEBP_PGO_MODE=GENERATE > /dev/null

echo "[2/4] Building with PGO GENERATE..."
make clean > /dev/null
make -j$(nproc) > /dev/null

# Step 2: Run Training Data
echo "[3/4] Running training data to generate profile..."
CWEBP="$BUILD_DIR/cwebp"

# We train on a mix of lossy and lossless, different qualities and methods
for img in "$IMAGES_DIR"/*.ppm; do
    if [ -f "$img" ]; then
        echo "  Training on $(basename "$img")..."
        "$CWEBP" -q 75 -m 4 "$img" -o /dev/null > /dev/null 2>&1
        "$CWEBP" -q 90 -m 6 "$img" -o /dev/null > /dev/null 2>&1
        "$CWEBP" -q 50 -m 0 "$img" -o /dev/null > /dev/null 2>&1
        "$CWEBP" -lossless -q 75 -m 4 "$img" -o /dev/null > /dev/null 2>&1
    fi
done

# Step 3: Rebuild with PGO USE
echo "[4/4] Rebuilding with PGO USE..."
cmake .. -DCMAKE_BUILD_TYPE=Release -DWEBP_BUILD_CWEBP=ON -DWEBP_BUILD_DWEBP=ON -DWEBP_USE_THREAD=ON -DWEBP_ENABLE_PERF_OPTS=ON -DWEBP_ENABLE_LTO=ON -DWEBP_PGO_MODE=USE > /dev/null
make clean > /dev/null
make -j$(nproc) > /dev/null

echo "============================================================"
echo "  PGO Training Complete. Binaries are now optimized."
echo "============================================================"
