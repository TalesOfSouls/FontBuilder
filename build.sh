#!/bin/bash
# Builds font_builder for Linux into ../build/font_builder/font_builder (same directory as build.bat)
#
# Usage: build.sh [-d|-r]       -d debug (default, address + undefined behavior sanitizer), -r release
#
# font_builder is plain C++ without SIMD -> no cpu feature flags, the binary runs on every cpu of the
# architecture it was built on (x86_64, aarch64, ...). CXX overrides the compiler (default g++).
# -ffp-contract=off: no fused multiply-add (gcc uses it by default on aarch64) -> the same output on every platform
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DESTINATION_DIR="$SCRIPT_DIR/../build/font_builder"
CXX="${CXX:-g++}"

BUILD_TYPE="DEBUG"
BUILD_FLAGS="-g -O0 -DDEBUG -Werror -fsanitize=address -fsanitize=undefined -fno-omit-frame-pointer"
if [ "$1" = "-r" ]; then
    BUILD_TYPE="RELEASE"
    BUILD_FLAGS="-O2 -DNDEBUG"
fi

mkdir -p "$DESTINATION_DIR"

echo "Building font_builder ($BUILD_TYPE, $(uname -m))"

$CXX $BUILD_FLAGS -Wall -Wextra -std=c++17 \
    -Wno-unused-result \
    "$SCRIPT_DIR/font_builder.cpp" \
    -o "$DESTINATION_DIR/font_builder"
