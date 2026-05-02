#!/bin/bash
# =============================================================================
# WebP Benchmark Comparison Script
# Compares baseline results against optimized results and prints a speedup table.
# Usage: ./benchmark/compare_results.sh [baseline.csv] [optimized.csv]
# =============================================================================

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
BASELINE="${1:-$SCRIPT_DIR/baseline_results.csv}"
OPTIMIZED="${2:-$SCRIPT_DIR/results.csv}"

if [ ! -f "$BASELINE" ]; then
    echo "ERROR: Baseline CSV not found: $BASELINE"
    exit 1
fi
if [ ! -f "$OPTIMIZED" ]; then
    echo "ERROR: Optimized CSV not found: $OPTIMIZED"
    exit 1
fi

echo "============================================================"
echo "  WebP Benchmark Comparison — $(date '+%Y-%m-%d')"
echo "  Baseline : $BASELINE"
echo "  Optimized: $OPTIMIZED"
echo "============================================================"
echo ""

# -------------------------------------------------------------------------
# Encode speedup table (per image × config)
# -------------------------------------------------------------------------
echo "=== ENCODE SPEEDUP (higher is better) ==="
printf "%-22s %-10s %-5s %-3s  %10s %10s  %8s\n" \
    "IMAGE" "MODE" "Q" "M" "BASE(ms)" "OPT(ms)" "SPEEDUP"
echo "-------------------------------------------------------------------------------------"

awk -F, '
NR==FNR {
    if (NR==1) next;  # skip header
    key = $1 "," $4 "," $5 "," $6;
    base_enc[key] = $7;
    base_dec[key] = $8;
    base_sz[key]  = $9;
    next;
}
FNR==1 { next; }  # skip header of second file
{
    key = $1 "," $4 "," $5 "," $6;
    if (key in base_enc && base_enc[key]+0 > 0) {
        speedup = base_enc[key] / $7;
        printf "%-22s %-10s %-5s %-3s  %10s %10s  %7.2fx\n",
            $1, $4, $5, $6, base_enc[key], $7, speedup;
    }
}
' "$BASELINE" "$OPTIMIZED"

echo ""

# -------------------------------------------------------------------------
# Decode speedup table
# -------------------------------------------------------------------------
echo "=== DECODE SPEEDUP (higher is better) ==="
printf "%-22s %-10s %-5s %-3s  %10s %10s  %8s\n" \
    "IMAGE" "MODE" "Q" "M" "BASE(ms)" "OPT(ms)" "SPEEDUP"
echo "-------------------------------------------------------------------------------------"

awk -F, '
NR==FNR {
    if (NR==1) next;
    key = $1 "," $4 "," $5 "," $6;
    base_dec[key] = $8;
    next;
}
FNR==1 { next; }
{
    key = $1 "," $4 "," $5 "," $6;
    if (key in base_dec && base_dec[key]+0 > 0) {
        speedup = base_dec[key] / $8;
        printf "%-22s %-10s %-5s %-3s  %10s %10s  %7.2fx\n",
            $1, $4, $5, $6, base_dec[key], $8, speedup;
    }
}
' "$BASELINE" "$OPTIMIZED"

echo ""

# -------------------------------------------------------------------------
# Aggregate summary
# -------------------------------------------------------------------------
echo "=== AGGREGATE SUMMARY ==="

awk -F, -v baseline="$BASELINE" '
BEGIN {
    # Read baseline
    while ((getline line < baseline) > 0) {
        n = split(line, f, ",");
        if (f[1]=="image") continue;
        key = f[1] "," f[4] "," f[5] "," f[6];
        base_enc[key] = f[7]+0;
        base_dec[key] = f[8]+0;
        base_sz[key]  = f[9]+0;
    }
    close(baseline);
}
FNR==1 { next; }
{
    key = $1 "," $4 "," $5 "," $6;
    if (!(key in base_enc)) next;

    # Encode
    if (base_enc[key] > 0 && $7 > 0) {
        enc_speedup_sum += base_enc[key] / $7;
        enc_n++;
    }

    # Decode
    if (base_dec[key] > 0 && $8 > 0) {
        dec_speedup_sum += base_dec[key] / $8;
        dec_n++;
    }

    # Size delta
    if (base_sz[key] > 0 && $9 > 0) {
        size_delta = ($9 - base_sz[key]) / base_sz[key] * 100;
        size_delta_sum += size_delta;
        size_n++;
        if (size_delta > max_size_delta) max_size_delta = size_delta;
        if (size_delta < min_size_delta) min_size_delta = size_delta;
    }
}
END {
    if (enc_n > 0)  printf "Average encode speedup : %.2fx  (over %d configs)\n", enc_speedup_sum/enc_n, enc_n;
    if (dec_n > 0)  printf "Average decode speedup : %.2fx  (over %d configs)\n", dec_speedup_sum/dec_n, dec_n;
    if (size_n > 0) {
        printf "Avg output size delta  : %+.2f%%\n", size_delta_sum/size_n;
        printf "Max output size delta  : %+.2f%%\n", max_size_delta;
        printf "Min output size delta  : %+.2f%%\n", min_size_delta;
    }
}
' "$OPTIMIZED"

echo ""
echo "Output size delta = (optimized - baseline) / baseline × 100"
echo "Negative delta means smaller (better) output. Positive means slightly larger."
echo "A delta within ±2% is acceptable for quality-equivalent encodes."
echo ""
echo "============================================================"
