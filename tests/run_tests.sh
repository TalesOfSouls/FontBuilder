#!/bin/bash
# Tests of font_builder (Linux + Windows, on Windows from Git Bash / the bash of the CI)
#
# Usage: tests/run_tests.sh [path to font_builder]
#     default: ../build/font_builder/font_builder(.exe), build it first with build.sh / build.bat
#
# Test data (tests/data):
#     inter_16_y*.json    real msdf-atlas-gen v1.4 layouts of Inter Regular (ASCII + ä + €, 16 px, pxrange 4),
#                         once with yOrigin bottom (default) and once with yOrigin top -> same .fonttxt
#     minimal.json        hand written layout, the expected output is verified by hand (tests/expected/minimal.fonttxt)
#     invalid_*.json      broken layouts -> font_builder has to fail
#
# The exit code is the number of failed tests
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DATA="$SCRIPT_DIR/data"
EXPECTED="$SCRIPT_DIR/expected"

BIN="$1"
if [ -z "$BIN" ]; then
    BIN="$SCRIPT_DIR/../../build/font_builder/font_builder"
    [ -f "$BIN.exe" ] && BIN="$BIN.exe"
fi

if [ ! -f "$BIN" ]; then
    echo "font_builder not found: $BIN (build it first: build.sh / build.bat)"
    exit 1
fi

OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

PASSED=0
FAILED=0

pass() { PASSED=$((PASSED + 1)); echo "  ok    $1"; }
fail() { FAILED=$((FAILED + 1)); echo "  FAIL  $1"; [ -n "$2" ] && sed 's/^/        /' "$2" | head -20; }

# expect_ok <name> <args...>: exit code 0
expect_ok() {
    local name="$1"; shift
    if "$BIN" "$@" > "$OUT/log" 2>&1; then pass "$name"; else fail "$name (exit code $?)" "$OUT/log"; fi
}

# expect_fail <name> <args...>: exit code != 0
expect_fail() {
    local name="$1"; shift
    if "$BIN" "$@" > "$OUT/log" 2>&1; then fail "$name (expected an error)" "$OUT/log"; else pass "$name"; fi
}

# expect_same <name> <expected file> <actual file>
expect_same() {
    if diff "$2" "$3" > "$OUT/diff" 2>&1; then pass "$1"; else fail "$1" "$OUT/diff"; fi
}

# expect_log <name> <text>: the output of the last run contains the text
expect_log() {
    if grep -q -- "$2" "$OUT/log"; then pass "$1"; else fail "$1 (missing \"$2\")" "$OUT/log"; fi
}

echo "font_builder tests ($BIN)"

# Conversion
expect_ok   "minimal layout" "$DATA/minimal.json" "$OUT/minimal.fonttxt" ./img/minimal.png
expect_same "minimal layout: hand verified output" "$EXPECTED/minimal.fonttxt" "$OUT/minimal.fonttxt"

expect_ok   "inter yOrigin bottom" "$DATA/inter_16_ybottom.json" "$OUT/bottom.fonttxt" ./img/font.png
expect_same "inter yOrigin bottom: expected output" "$EXPECTED/inter_16.fonttxt" "$OUT/bottom.fonttxt"

expect_ok   "inter yOrigin top" "$DATA/inter_16_ytop.json" "$OUT/top.fonttxt" ./img/font.png
expect_same "inter yOrigin top: same output as yOrigin bottom" "$EXPECTED/inter_16.fonttxt" "$OUT/top.fonttxt"

# Format rules of the engine loader (font_from_file_txt)
GLYPH_COUNT="$(sed -n 's/^glyph_count: //p' "$OUT/bottom.fonttxt")"
GLYPH_LINES="$(tail -n +7 "$OUT/bottom.fonttxt" | grep -c .)"
if [ "$GLYPH_COUNT" = "$GLYPH_LINES" ]; then pass "glyph_count = number of glyph lines"; else fail "glyph_count $GLYPH_COUNT != $GLYPH_LINES glyph lines"; fi

if [ "$(sed -n 6p "$OUT/bottom.fonttxt" | cut -d: -f1)" = "glyph_count" ]; then pass "glyph_count is the last header line"; else fail "glyph_count is not the last header line"; fi

if tail -n +7 "$OUT/bottom.fonttxt" | cut -d' ' -f1 | sort -n -c 2> /dev/null; then pass "codepoints ascending"; else fail "codepoints not ascending"; fi

if tail -n +7 "$OUT/bottom.fonttxt" | cut -d' ' -f1 | grep -qx 9 && tail -n +7 "$OUT/bottom.fonttxt" | cut -d' ' -f1 | grep -qx 10; then
    pass "tab + line break glyphs added"
else
    fail "tab + line break glyphs missing"
fi

# Warnings
expect_ok   "msdf atlas (not mtsdf) is converted" "$DATA/warning_msdf_type.json" "$OUT/msdf.fonttxt" ./a.png
expect_log  "msdf atlas: warning" "expects \"mtsdf\""

# Errors
expect_fail "no arguments"
expect_fail "missing input file" "$DATA/does_not_exist.json" "$OUT/x.fonttxt" ./a.png
TEXTURE_31="./img/abcdefghijklmnopqrstu.png"   # 31 characters = max. (Font::texture_name is char[32])
expect_ok   "texture path with 31 characters" "$DATA/minimal.json" "$OUT/x.fonttxt" "$TEXTURE_31"
expect_fail "texture path with 32 characters" "$DATA/minimal.json" "$OUT/x.fonttxt" "${TEXTURE_31/u/uv}"
expect_fail "unwritable output" "$DATA/minimal.json" "$OUT/missing_dir/x.fonttxt" ./a.png
for file in "$DATA"/invalid_*.json; do
    expect_fail "$(basename "$file" .json)" "$file" "$OUT/x.fonttxt" ./a.png
done

# Complete pipeline (font -> msdf-atlas-gen -> font_builder), only where msdf-atlas-gen exists:
# Windows: vendored release binary, otherwise MSDF_ATLAS_GEN (e.g. tools/msdf-atlas-gen/build_linux.sh)
MSDF="${MSDF_ATLAS_GEN:-}"
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) MSDF="${MSDF:-$SCRIPT_DIR/../tools/msdf-atlas-gen/windows/msdf-atlas-gen.exe}" ;;
esac

if [ -n "$MSDF" ] && [ -f "$MSDF" ]; then
    # Same arguments as the test data (listed in the header of this file)
    if "$MSDF" -font "$SCRIPT_DIR/../fonts/Inter/Inter-Regular.ttf" -chars "[0x20,0x7E],0xE4,0x20AC" \
        -type mtsdf -format png -size 16 -pxrange 4 -potr \
        -imageout "$OUT/pipeline.png" -json "$OUT/pipeline.json" > "$OUT/log" 2>&1
    then
        pass "pipeline: msdf-atlas-gen"
        expect_same "pipeline: atlas layout = test data" "$DATA/inter_16_ybottom.json" "$OUT/pipeline.json"
        expect_ok   "pipeline: font_builder" "$OUT/pipeline.json" "$OUT/pipeline.fonttxt" ./img/font.png
        expect_same "pipeline: expected output" "$EXPECTED/inter_16.fonttxt" "$OUT/pipeline.fonttxt"
    else
        fail "pipeline: msdf-atlas-gen" "$OUT/log"
    fi
else
    echo "  skip  pipeline (no msdf-atlas-gen, set MSDF_ATLAS_GEN)"
fi

echo "$PASSED passed, $FAILED failed"
exit $FAILED
