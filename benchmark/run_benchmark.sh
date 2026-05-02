#!/bin/bash
# =============================================================================
# WebP Benchmark Script
# Measures encoding and decoding times for various images and settings.
# Usage: ./benchmark/run_benchmark.sh [build_dir]
# =============================================================================

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="${1:-$PROJECT_DIR/build}"
IMAGES_DIR="$SCRIPT_DIR/images"
OUTPUT_DIR="$SCRIPT_DIR/output"
RESULTS_FILE="$SCRIPT_DIR/results.csv"

CWEBP="$BUILD_DIR/cwebp"
DWEBP="$BUILD_DIR/dwebp"

# Number of iterations per test for averaging
ITERATIONS=5

# Verify binaries exist
if [ ! -f "$CWEBP" ]; then
    echo "ERROR: cwebp not found at $CWEBP"
    echo "Build the project first or pass the build directory as argument."
    exit 1
fi
if [ ! -f "$DWEBP" ]; then
    echo "ERROR: dwebp not found at $DWEBP"
    exit 1
fi

mkdir -p "$OUTPUT_DIR"

# Print header
echo "============================================================"
echo "  WebP Benchmark - $(date)"
echo "  cwebp: $CWEBP"
echo "  Iterations per test: $ITERATIONS"
echo "============================================================"
echo ""

# Print CPU info
echo "CPU: $(grep 'model name' /proc/cpuinfo | head -1 | cut -d: -f2 | xargs)"
echo "Cores: $(nproc)"
echo ""

# CSV header
echo "image,dimensions,input_size_bytes,mode,quality,method,encode_time_ms,decode_time_ms,output_size_bytes,compression_ratio" > "$RESULTS_FILE"

# Function to measure time in milliseconds
measure_time_ms() {
    local cmd="$1"
    local total_ms=0
    local count=0

    for ((i=1; i<=ITERATIONS; i++)); do
        # Use bash built-in TIMEFORMAT for millisecond precision
        local start_ns=$(date +%s%N)
        eval "$cmd" > /dev/null 2>&1
        local end_ns=$(date +%s%N)
        local elapsed_ms=$(( (end_ns - start_ns) / 1000000 ))
        total_ms=$((total_ms + elapsed_ms))
        count=$((count + 1))
    done

    echo $((total_ms / count))
}

# Test configurations: mode quality method
CONFIGS=(
    "lossy 75 4"      # Default lossy
    "lossy 75 0"      # Fast lossy
    "lossy 75 6"      # Best lossy
    "lossy 50 0"      # Low quality fast
    "lossy 90 4"      # High quality default
    "lossless 75 0"   # Fast lossless
    "lossless 75 4"   # Default lossless
    "lossless 75 6"   # Best lossless
)

# Find all PPM images
PPM_FILES=($(find "$IMAGES_DIR" -name "*.ppm" -type f | sort))

if [ ${#PPM_FILES[@]} -eq 0 ]; then
    echo "ERROR: No PPM images found in $IMAGES_DIR"
    exit 1
fi

echo "Found ${#PPM_FILES[@]} test images."
echo ""

printf "%-25s %-12s %-10s %-5s %-3s %10s %10s %10s %8s\n" \
    "IMAGE" "DIMENSIONS" "MODE" "Q" "M" "ENC(ms)" "DEC(ms)" "OUT(B)" "RATIO"
echo "-----------------------------------------------------------------------------------------------------------"

for img_path in "${PPM_FILES[@]}"; do
    img_name=$(basename "$img_path" .ppm)
    img_size=$(stat -c%s "$img_path")

    # Get dimensions from PPM header
    dims=$(head -2 "$img_path" | tail -1)

    for config in "${CONFIGS[@]}"; do
        read -r mode quality method <<< "$config"

        out_file="$OUTPUT_DIR/${img_name}_${mode}_q${quality}_m${method}.webp"
        decoded_file="$OUTPUT_DIR/${img_name}_decoded.ppm"

        # Build cwebp command
        cwebp_cmd="$CWEBP"
        if [ "$mode" = "lossless" ]; then
            cwebp_cmd="$cwebp_cmd -lossless"
        fi
        cwebp_cmd="$cwebp_cmd -q $quality -m $method -mt '$img_path' -o '$out_file'"

        # Measure encode time
        enc_ms=$(measure_time_ms "$cwebp_cmd")

        # Get output size
        if [ -f "$out_file" ]; then
            out_size=$(stat -c%s "$out_file")
        else
            out_size=0
        fi

        # Build dwebp command
        dwebp_cmd="$DWEBP '$out_file' -o '$decoded_file'"

        # Measure decode time
        if [ -f "$out_file" ]; then
            dec_ms=$(measure_time_ms "$dwebp_cmd")
        else
            dec_ms=0
        fi

        # Compression ratio
        if [ "$out_size" -gt 0 ]; then
            ratio=$(echo "scale=2; $img_size / $out_size" | bc)
        else
            ratio="N/A"
        fi

        # Print result
        printf "%-25s %-12s %-10s %-5s %-3s %10s %10s %10s %8s\n" \
            "$img_name" "$dims" "$mode" "$quality" "$method" \
            "$enc_ms" "$dec_ms" "$out_size" "${ratio}x"

        # Append to CSV
        echo "$img_name,$dims,$img_size,$mode,$quality,$method,$enc_ms,$dec_ms,$out_size,$ratio" >> "$RESULTS_FILE"

        # Clean up decoded file
        rm -f "$decoded_file"
    done
    echo ""
done

echo "============================================================"
echo "Results saved to: $RESULTS_FILE"
echo "============================================================"

# Summary statistics
echo ""
echo "=== SUMMARY ==="
echo "Total lossy encode configs tested: $(grep ',lossy,' "$RESULTS_FILE" | wc -l)"
echo "Total lossless encode configs tested: $(grep ',lossless,' "$RESULTS_FILE" | wc -l)"

# Average encode time for default settings (q75 m4)
avg_enc=$(awk -F, '$4=="lossy" && $5==75 && $6==4 {sum+=$7; n++} END {if(n>0) printf "%.0f", sum/n}' "$RESULTS_FILE")
echo "Average lossy encode time (q75 m4): ${avg_enc}ms"

avg_enc_fast=$(awk -F, '$4=="lossy" && $5==75 && $6==0 {sum+=$7; n++} END {if(n>0) printf "%.0f", sum/n}' "$RESULTS_FILE")
echo "Average lossy encode time (q75 m0): ${avg_enc_fast}ms"

avg_lossless=$(awk -F, '$4=="lossless" && $6==4 {sum+=$7; n++} END {if(n>0) printf "%.0f", sum/n}' "$RESULTS_FILE")
echo "Average lossless encode time (m4): ${avg_lossless}ms"
