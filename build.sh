#!/bin/bash
# Builds font_builder for Linux into ../build/font_builder/font_builder (same directory name as build.bat)
# font_builder is plain C++ (no SIMD) -> portable flags, the binary runs on every x64 cpu
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$SCRIPT_DIR/../build/font_builder"

g++ -Wall -Wextra -O2 -std=c++11 \
    -Wno-unused-result \
    "$SCRIPT_DIR/font_builder.cpp" \
    -o "$SCRIPT_DIR/../build/font_builder/font_builder"
