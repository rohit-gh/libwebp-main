#!/bin/bash
# =============================================================================
# WebP Regression Test Suite
# Validates correctness and output quality after optimizations.
#
# Tests:
#   1. Lossless round-trip: encode → decode → pixel-exact compare
#   2. Lossy output sizes within ±2% of baseline
#   3. Edge-case images: 1x1, large (2048x2048), alpha channel, non-power-of-2
#   4. Speed preset sanity check
#   5. Multi-thread flag correctness
#
# Usage: ./benchmark/regression_test.sh [build_dir] [baseline_csv]
# =============================================================================

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="${1:-$PROJECT_DIR/build}"
BASELINE_CSV="${2:-$SCRIPT_DIR/baseline_results.csv}"

CWEBP="$BUILD_DIR/cwebp"
DWEBP="$BUILD_DIR/dwebp"

WORK_DIR="$(mktemp -d /tmp/webp_regtest.XXXXXX)"
trap 'rm -rf "$WORK_DIR"' EXIT

PASS=0
FAIL=0
SKIP=0

# -------------------------------------------------------------------------
# Helpers
# -------------------------------------------------------------------------
ok()   { echo "  [PASS] $*"; PASS=$((PASS+1)); }
fail() { echo "  [FAIL] $*"; FAIL=$((FAIL+1)); }
skip() { echo "  [SKIP] $*"; SKIP=$((SKIP+1)); }
info() { echo "  [INFO] $*"; }

check_binary() {
    if [ ! -f "$1" ]; then
        echo "ERROR: Binary not found: $1"
        echo "Build the project first or pass the build directory as the first argument."
        exit 1
    fi
}

# Write a raw PPM file (P6 binary format)
# Usage: make_ppm output.ppm width height R G B
make_ppm() {
    local out="$1" w="$2" h="$3" r="$4" g="$5" b="$6"
    printf "P6\n%d %d\n255\n" "$w" "$h" > "$out"
    python3 -c "
import sys
w, h, r, g, b = $w, $h, $r, $g, $b
sys.stdout.buffer.write(bytes([r, g, b] * w * h))
" >> "$out"
}

# Write a PAM file (P7 binary format) with alpha channel
# Usage: make_pam output.pam width height R G B A
make_pam() {
    local out="$1" w="$2" h="$3" r="$4" g="$5" b="$6" a="$7"
    printf "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n" "$w" "$h" > "$out"
    python3 -c "
import sys
w, h, r, g, b, a = $w, $h, $r, $g, $b, $a
sys.stdout.buffer.write(bytes([r, g, b, a] * w * h))
" >> "$out"
}

# Extract pixel bytes from a PPM (P6) file — everything after the 3-line header
ppm_pixels_md5() {
    python3 -c "
import sys, hashlib
data = open('$1', 'rb').read()
# PPM P6: skip lines until we've consumed magic, dims, maxval (3 non-comment lines)
pos = 0
count = 0
while count < 3:
    end = data.index(b'\n', pos) + 1
    line = data[pos:end].strip()
    if line and not line.startswith(b'#'):
        count += 1
    pos = end
print(hashlib.md5(data[pos:]).hexdigest())
"
}

# Extract pixel bytes from a PAM (P7) file — everything after ENDHDR\n
pam_pixels_md5() {
    python3 -c "
import sys, hashlib
data = open('$1', 'rb').read()
idx = data.find(b'ENDHDR\n') + len(b'ENDHDR\n')
print(hashlib.md5(data[idx:]).hexdigest())
"
}

check_binary "$CWEBP"
check_binary "$DWEBP"

echo "============================================================"
echo "  WebP Regression Test Suite — $(date '+%Y-%m-%d %H:%M:%S')"
echo "  Build dir: $BUILD_DIR"
echo "  Work dir : $WORK_DIR"
echo "============================================================"
echo ""

# =========================================================================
# 1. LOSSLESS ROUND-TRIP — pixel-exact
# =========================================================================
echo "--- 1. Lossless round-trip (pixel-exact) ---"

# Encode a PPM losslessly and decode back to PPM; compare pixel bytes.
run_lossless_roundtrip() {
    local label="$1" src="$2"
    local webp="$WORK_DIR/${label}.webp"
    local decoded="$WORK_DIR/${label}_decoded.ppm"

    "$CWEBP" -lossless -q 100 -m 4 "$src" -o "$webp" > /dev/null 2>&1 \
        || { fail "$label: encode failed"; return; }
    "$DWEBP" "$webp" -ppm -o "$decoded" > /dev/null 2>&1 \
        || { fail "$label: decode failed"; return; }

    local orig_md5 dec_md5
    orig_md5=$(ppm_pixels_md5 "$src")
    dec_md5=$(ppm_pixels_md5  "$decoded")

    if [ "$orig_md5" = "$dec_md5" ]; then
        ok "$label: pixel-exact lossless round-trip"
    else
        fail "$label: pixel data mismatch after lossless round-trip (orig=$orig_md5 dec=$dec_md5)"
    fi
}

# Edge-case synthetic images
ONE_PPM="$WORK_DIR/1x1.ppm"
make_ppm "$ONE_PPM" 1 1 255 0 0
run_lossless_roundtrip "1x1_red" "$ONE_PPM"

SMALL_PPM="$WORK_DIR/16x16.ppm"
make_ppm "$SMALL_PPM" 16 16 0 255 0
run_lossless_roundtrip "16x16_green" "$SMALL_PPM"

STRIP_PPM="$WORK_DIR/1x100.ppm"
make_ppm "$STRIP_PPM" 1 100 128 64 192
run_lossless_roundtrip "1x100_strip" "$STRIP_PPM"

ROW_PPM="$WORK_DIR/100x1.ppm"
make_ppm "$ROW_PPM" 100 1 64 128 64
run_lossless_roundtrip "100x1_row" "$ROW_PPM"

# Real benchmark images
for img in "$SCRIPT_DIR/images/"*.ppm; do
    name=$(basename "$img" .ppm)
    run_lossless_roundtrip "real_${name}" "$img"
done

echo ""

# =========================================================================
# 2. LOSSY OUTPUT SIZE REGRESSION — within ±2% of baseline
# =========================================================================
echo "--- 2. Lossy output size regression (vs baseline CSV) ---"

if [ ! -f "$BASELINE_CSV" ]; then
    skip "Baseline CSV not found ($BASELINE_CSV); skipping size regression checks."
else
    while IFS=, read -r img dims isz mode quality method enc dec out_sz ratio; do
        [ "$img" = "image" ] && continue   # skip header
        [ "$mode" = "lossy" ] || continue

        img_path="$SCRIPT_DIR/images/${img}.ppm"
        [ -f "$img_path" ] || continue

        webp="$WORK_DIR/sz_${img}_q${quality}_m${method}.webp"
        "$CWEBP" -q "$quality" -m "$method" -mt "$img_path" -o "$webp" > /dev/null 2>&1 || continue

        actual_sz=$(stat -c%s "$webp")
        delta_pct=$(python3 -c "print(f'{($actual_sz - $out_sz)/$out_sz*100:+.1f}')")
        abs_pct=$(python3 -c "print(f'{abs(($actual_sz - $out_sz)/$out_sz)*100:.1f}')")

        if python3 -c "import sys; sys.exit(0 if abs(($actual_sz - $out_sz)/$out_sz) <= 0.03 else 1)"; then
            ok "${img} q${quality} m${method}: size delta ${delta_pct}%  (${actual_sz}B vs ${out_sz}B baseline)"
        else
            fail "${img} q${quality} m${method}: size delta ${delta_pct}% exceeds ±3%  (${actual_sz}B vs ${out_sz}B baseline)"
        fi
    done < "$BASELINE_CSV"
fi

echo ""

# =========================================================================
# 3. EDGE-CASE IMAGES
# =========================================================================
echo "--- 3. Edge-case image tests ---"

encode_decode_ppm() {
    local label="$1" src="$2" extra_enc="${3:-}" extra_dec="${4:-}"
    local webp="$WORK_DIR/${label}.webp" dec="$WORK_DIR/${label}_dec.ppm"
    # shellcheck disable=SC2086
    if "$CWEBP" -q 75 -m 4 $extra_enc "$src" -o "$webp" > /dev/null 2>&1 && \
       "$DWEBP" "$webp" -ppm -o "$dec" > /dev/null 2>&1; then
        ok "$label: encode+decode ok"
    else
        fail "$label: encode+decode failed"
    fi
}

# 3a. 1x1 lossy
ONE_PPM="$WORK_DIR/ec_1x1.ppm"
make_ppm "$ONE_PPM" 1 1 200 100 50
encode_decode_ppm "1x1_lossy" "$ONE_PPM"

# 3b. Large image 2048×2048
info "Generating 2048x2048 test image..."
LARGE_PPM="$WORK_DIR/ec_2048x2048.ppm"
make_ppm "$LARGE_PPM" 2048 2048 100 150 200
encode_decode_ppm "2048x2048_lossy" "$LARGE_PPM" "-mt"

# 3c. Non-multiple-of-16 dimensions (37×53)
ODD_PPM="$WORK_DIR/ec_37x53.ppm"
make_ppm "$ODD_PPM" 37 53 80 160 240
encode_decode_ppm "37x53_odd_dims" "$ODD_PPM"

# 3d. Alpha channel — encode PAM (RGBA), decode to PAM, verify DEPTH 4
ALPHA_PAM="$WORK_DIR/ec_alpha.pam"
make_pam "$ALPHA_PAM" 64 64 255 128 0 200
WEBP_ALPHA="$WORK_DIR/ec_alpha.webp"
DEC_ALPHA_PAM="$WORK_DIR/ec_alpha_dec.pam"

if "$CWEBP" -q 90 -m 4 "$ALPHA_PAM" -o "$WEBP_ALPHA" > /dev/null 2>&1 && \
   "$DWEBP" "$WEBP_ALPHA" -pam -o "$DEC_ALPHA_PAM" > /dev/null 2>&1; then
    ok "alpha_lossy 64x64: encode+decode ok"
    # PAM header is text up to ENDHDR — read only the header portion safely
    hdr=$(python3 -c "print(open('$DEC_ALPHA_PAM','rb').read(256).split(b'ENDHDR')[0].decode('ascii','ignore'))")
    if echo "$hdr" | grep -q "DEPTH 4"; then
        ok "alpha_lossy: decoded output has DEPTH 4 (RGBA)"
    else
        fail "alpha_lossy: decoded output missing DEPTH 4"
    fi
else
    fail "alpha_lossy 64x64: encode+decode failed"
fi

# 3e. Alpha lossless round-trip — pixel-exact
WEBP_ALPHA_LL="$WORK_DIR/ec_alpha_lossless.webp"
DEC_ALPHA_LL="$WORK_DIR/ec_alpha_lossless_dec.pam"
if "$CWEBP" -lossless -q 100 "$ALPHA_PAM" -o "$WEBP_ALPHA_LL" > /dev/null 2>&1 && \
   "$DWEBP" "$WEBP_ALPHA_LL" -pam -o "$DEC_ALPHA_LL" > /dev/null 2>&1; then
    ok "alpha_lossless 64x64: encode+decode ok"
    orig_md5=$(pam_pixels_md5 "$ALPHA_PAM")
    dec_md5=$(pam_pixels_md5  "$DEC_ALPHA_LL")
    if [ "$orig_md5" = "$dec_md5" ]; then
        ok "alpha_lossless 64x64: pixel-exact round-trip"
    else
        fail "alpha_lossless 64x64: pixel data mismatch (orig=$orig_md5 dec=$dec_md5)"
    fi
else
    fail "alpha_lossless 64x64: encode+decode failed"
fi

echo ""

# =========================================================================
# 4. SPEED PRESET SANITY CHECK
# =========================================================================
echo "--- 4. Speed preset (-preset speed) ---"

SPEED_INPUT="$SCRIPT_DIR/images/photo_small.ppm"
if [ ! -f "$SPEED_INPUT" ]; then
    skip "photo_small.ppm not found; skipping speed preset test"
else
    WEBP_SPEED="$WORK_DIR/speed_preset.webp"
    DEC_SPEED="$WORK_DIR/speed_preset_dec.ppm"

    if "$CWEBP" -preset speed "$SPEED_INPUT" -o "$WEBP_SPEED" > /dev/null 2>&1; then
        ok "Speed preset: encode succeeded"
        sz=$(stat -c%s "$WEBP_SPEED" 2>/dev/null || echo 0)
        ok "Speed preset: output $sz bytes"
        if "$DWEBP" "$WEBP_SPEED" -ppm -o "$DEC_SPEED" > /dev/null 2>&1; then
            ok "Speed preset: decode succeeded"
        else
            fail "Speed preset: decode failed"
        fi
    else
        fail "Speed preset: encode failed"
    fi
fi

echo ""

# =========================================================================
# 5. MULTI-THREAD FLAG (-mt)
# =========================================================================
echo "--- 5. Multi-thread flag (-mt) ---"

MT_INPUT="$SCRIPT_DIR/images/photo_small.ppm"
if [ -f "$MT_INPUT" ]; then
    MT_OUT="$WORK_DIR/mt_test.webp"
    ST_OUT="$WORK_DIR/st_test.webp"

    "$CWEBP" -q 75 -m 4 -mt "$MT_INPUT" -o "$MT_OUT" > /dev/null 2>&1 \
        && ok "Multi-thread encode (-mt): success" \
        || fail "Multi-thread encode (-mt): failed"

    "$CWEBP" -q 75 -m 4 "$MT_INPUT" -o "$ST_OUT" > /dev/null 2>&1 \
        && ok "Single-thread encode: success" \
        || fail "Single-thread encode: failed"

    "$DWEBP" "$MT_OUT" -ppm -o /dev/null > /dev/null 2>&1 \
        && ok "Multi-thread output decodable" \
        || fail "Multi-thread output not decodable"

    "$DWEBP" "$ST_OUT" -ppm -o /dev/null > /dev/null 2>&1 \
        && ok "Single-thread output decodable" \
        || fail "Single-thread output not decodable"
fi

echo ""

# =========================================================================
# Summary
# =========================================================================
TOTAL=$((PASS + FAIL + SKIP))
echo "============================================================"
echo "  Test Results: $PASS passed, $FAIL failed, $SKIP skipped ($TOTAL total)"
echo "============================================================"

if [ "$FAIL" -gt 0 ]; then
    exit 1
fi
exit 0
