#!/bin/bash
# =============================================================================
# install.sh — Install the optimised libwebp build as rwebp / rdwebp
#
# Installs the binaries built in this repo as:
#   /usr/local/bin/rwebp   (optimised cwebp)
#   /usr/local/bin/rdwebp  (optimised dwebp)
#
# The system's existing cwebp / dwebp are never touched.
#
# Usage:
#   bash install.sh               # use default build dir (./build)
#   bash install.sh /custom/build # specify a different build dir
#   bash install.sh --uninstall   # remove rwebp / rdwebp from the system
# =============================================================================

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
INSTALL_DIR="/usr/local/bin"
RWEBP="$INSTALL_DIR/rwebp"
RDWEBP="$INSTALL_DIR/rdwebp"

# -------------------------------------------------------------------------
# Uninstall mode
# -------------------------------------------------------------------------
if [ "${1:-}" = "--uninstall" ]; then
    echo "Removing rwebp and rdwebp from $INSTALL_DIR ..."
    sudo rm -f "$RWEBP" "$RDWEBP"
    echo "Done. Removed:"
    echo "  $RWEBP"
    echo "  $RDWEBP"
    exit 0
fi

# -------------------------------------------------------------------------
# Locate build directory
# -------------------------------------------------------------------------
BUILD_DIR="${1:-$SCRIPT_DIR/build}"

CWEBP_SRC="$BUILD_DIR/cwebp"
DWEBP_SRC="$BUILD_DIR/dwebp"

if [ ! -f "$CWEBP_SRC" ] || [ ! -f "$DWEBP_SRC" ]; then
    echo "ERROR: Optimised binaries not found in $BUILD_DIR"
    echo ""
    echo "Build them first:"
    echo "  cmake -B build \\"
    echo "    -DCMAKE_BUILD_TYPE=Release \\"
    echo "    -DWEBP_BUILD_CWEBP=ON \\"
    echo "    -DWEBP_BUILD_DWEBP=ON \\"
    echo "    -DWEBP_ENABLE_PERF_OPTIMIZATION=ON \\"
    echo "    -DWEBP_ENABLE_LTO=ON"
    echo "  cmake --build build -j\$(nproc)"
    exit 1
fi

# -------------------------------------------------------------------------
# Sanity-check: make sure we are not overwriting the system cwebp
# -------------------------------------------------------------------------
SYSTEM_CWEBP="$(command -v cwebp 2>/dev/null || true)"
if [ -n "$SYSTEM_CWEBP" ]; then
    RESOLVED="$(realpath "$SYSTEM_CWEBP")"
    if [ "$RESOLVED" = "$RWEBP" ] || [ "$RESOLVED" = "$RDWEBP" ]; then
        echo "ERROR: $SYSTEM_CWEBP points to $RWEBP — refusing to overwrite."
        exit 1
    fi
fi

# -------------------------------------------------------------------------
# Print what we are about to install
# -------------------------------------------------------------------------
echo "============================================================"
echo "  Installing optimised WebP tools"
echo "============================================================"
echo ""
echo "  Source binaries:"
echo "    cwebp : $CWEBP_SRC  ($(du -h "$CWEBP_SRC" | cut -f1))"
echo "    dwebp : $DWEBP_SRC  ($(du -h "$DWEBP_SRC" | cut -f1))"
echo ""
echo "  Installing as:"
echo "    $RWEBP"
echo "    $RDWEBP"
echo ""
echo "  System cwebp is untouched: ${SYSTEM_CWEBP:-<not found>}"
echo ""

# Show version of binaries being installed
echo "  Version: $("$CWEBP_SRC" -version 2>&1 | head -1)"
echo ""

# -------------------------------------------------------------------------
# Install
# -------------------------------------------------------------------------
sudo install -m 755 "$CWEBP_SRC" "$RWEBP"
sudo install -m 755 "$DWEBP_SRC" "$RDWEBP"

# -------------------------------------------------------------------------
# Verify
# -------------------------------------------------------------------------
echo "Verifying installation ..."
echo ""

RWEBP_VERSION="$("$RWEBP" -version 2>&1 | head -1)"
RDWEBP_VERSION="$("$RDWEBP" -version 2>&1 | head -1)"

echo "  rwebp  -> $RWEBP  (version $RWEBP_VERSION)"
echo "  rdwebp -> $RDWEBP  (version $RDWEBP_VERSION)"
echo ""

# Quick encode/decode smoke test
TMPDIR="$(mktemp -d /tmp/rwebp_install_test.XXXXXX)"
trap 'rm -rf "$TMPDIR"' EXIT

# Create a minimal 4x4 red PPM
printf "P6\n4 4\n255\n" > "$TMPDIR/test.ppm"
python3 -c "import sys; sys.stdout.buffer.write(bytes([255,0,0]*16))" >> "$TMPDIR/test.ppm"

"$RWEBP"  -q 75 "$TMPDIR/test.ppm" -o "$TMPDIR/test.webp"  > /dev/null 2>&1
"$RDWEBP" "$TMPDIR/test.webp" -ppm -o "$TMPDIR/decoded.ppm" > /dev/null 2>&1
echo "  Smoke test: encode + decode OK"
echo ""

echo "============================================================"
echo "  Installation complete."
echo ""
echo "  Usage:"
echo "    rwebp  -q 80 input.png -o output.webp   # encode"
echo "    rdwebp output.webp -o result.png         # decode"
echo ""
echo "  Fast encoding preset:"
echo "    rwebp -preset speed input.png -o output.webp"
echo ""
echo "  To uninstall:"
echo "    bash $0 --uninstall"
echo "============================================================"
