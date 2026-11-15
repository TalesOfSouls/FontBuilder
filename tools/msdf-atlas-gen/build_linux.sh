#!/bin/sh
# Builds msdf-atlas-gen for Linux from the vendored source (source/) into linux/msdf-atlas-gen
#
# Requirements (Debian/Ubuntu): sudo apt install cmake g++ make libfreetype-dev libpng-dev
#
# The build doesn't use vcpkg + Skia (the official Windows build does):
#     Skia only cleans up non-compliant geometry (e.g. overlapping contours) of some fonts.
#     For such fonts the Windows build can create cleaner glyphs, regular fonts produce the same atlas.
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${TMPDIR:-/tmp}/msdf-atlas-gen-build-$$"

cmake -S "$SCRIPT_DIR/source" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DMSDF_ATLAS_USE_VCPKG=OFF \
    -DMSDF_ATLAS_USE_SKIA=OFF

cmake --build "$BUILD_DIR" --config Release -j "$(nproc 2>/dev/null || echo 4)"

mkdir -p "$SCRIPT_DIR/linux"
cp "$BUILD_DIR/bin/msdf-atlas-gen" "$SCRIPT_DIR/linux/msdf-atlas-gen" 2>/dev/null \
    || cp "$(find "$BUILD_DIR" -type f -name msdf-atlas-gen -perm -u+x | head -n 1)" "$SCRIPT_DIR/linux/msdf-atlas-gen"
chmod +x "$SCRIPT_DIR/linux/msdf-atlas-gen"

rm -rf "$BUILD_DIR"

"$SCRIPT_DIR/linux/msdf-atlas-gen" -version
echo "Built $SCRIPT_DIR/linux/msdf-atlas-gen"
