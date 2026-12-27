#!/bin/sh
# Generates the ui font of the GameEditor, Linux version of generate_ui_font.bat
#
# msdf-atlas-gen renders the font (.ttf) + charset into a mtsdf atlas (.png) with a layout file (.json).
# The font_builder converts the layout to .fonttxt (format of cOMS/font/Font.h) and at the end the
# .fonttxt + .png are copied into the theme of the GameEditor.
#
# Usage: ./generate_ui_font.sh [font.ttf] [charset.txt] [theme directory]
#     defaults: fonts/Inter/Inter-Light.ttf, charsets/extended_ascii.txt, ../GameEditor/assets/themes/default
#
# msdf-atlas-gen: vendored in tools/msdf-atlas-gen (v1.4.0, MIT license), built from source if the binary is missing
# (tools/msdf-atlas-gen/build_linux.sh), MSDF_ATLAS_GEN overrides the binary
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

FONT="${1:-$SCRIPT_DIR/fonts/Inter/Inter-Light.ttf}"
CHARSET="${2:-$SCRIPT_DIR/charsets/extended_ascii.txt}"
THEME_DIR="${3:-$SCRIPT_DIR/../GameEditor/assets/themes/default}"
MSDF_ATLAS_GEN="${MSDF_ATLAS_GEN:-$SCRIPT_DIR/tools/msdf-atlas-gen/linux/msdf-atlas-gen}"
FONT_BUILDER="$SCRIPT_DIR/../build/font_builder/font_builder"

# Atlas settings (same as generate_ui_font.bat)
# WARNING: The ui shader needs the same values (FONT_ATLAS_SIZE, FONT_ATLAS_PXRANGE in GameAssets/shaders/opengl/ui/ui.fs + framebuffer/atlas_cache.fs)
SIZE=48
PXRANGE=6

# Names inside of the theme (the .fonttxt references the texture relative to the theme directory)
# WARNING: The texture path must be < 32 characters (Font::texture_name)
FONT_FILE="ui_font.fonttxt"
TEXTURE_FILE="img/ui_font_atlas.png"
TEXTURE_REF="./img/ui_font_atlas.png"

for path in "$FONT" "$CHARSET" "$THEME_DIR"; do
    if [ ! -e "$path" ]; then
        echo "ERROR: not found: $path"
        exit 1
    fi
done

if [ ! -x "$MSDF_ATLAS_GEN" ]; then
    echo "msdf-atlas-gen not built yet -> building it from tools/msdf-atlas-gen/source"
    sh "$SCRIPT_DIR/tools/msdf-atlas-gen/build_linux.sh"
fi

if [ ! -x "$FONT_BUILDER" ]; then
    bash "$SCRIPT_DIR/build.sh"
fi

WORK_DIR="$(mktemp -d)"
trap 'rm -rf "$WORK_DIR"' EXIT

# Create the atlas image and its layout
#     -type mtsdf: the ui shader reads the true signed distance from the alpha channel (GameAssets/shaders/opengl/ui/ui.fs)
#     -potr:       smallest power of two atlas that fits all glyphs
"$MSDF_ATLAS_GEN" -font "$FONT" -charset "$CHARSET" -type mtsdf -format png -size "$SIZE" -pxrange "$PXRANGE" -potr \
    -imageout "$WORK_DIR/ui_font.png" -json "$WORK_DIR/ui_font.json"

# Convert the layout to our own font format
"$FONT_BUILDER" "$WORK_DIR/ui_font.json" "$WORK_DIR/$FONT_FILE" "$TEXTURE_REF"

# Copy the result into the theme of the GameEditor
cp "$WORK_DIR/$FONT_FILE" "$THEME_DIR/$FONT_FILE"
cp "$WORK_DIR/ui_font.png" "$THEME_DIR/$TEXTURE_FILE"

echo "Font written to $THEME_DIR/$FONT_FILE + $THEME_DIR/$TEXTURE_FILE"
echo "Rebuild the asset archives of the GameEditor"
