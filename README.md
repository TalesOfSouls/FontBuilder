# FontBuilder

Creates the font files (`.fonttxt` + atlas `.png`) of the engine from a TrueType/OpenType font.

The text is rendered with a **signed distance field (SDF)**: the atlas stores the distance to the glyph outline instead
of the glyph pixels, so one atlas renders sharp text at any size (11 px HUD text as well as 56 px titles).

```
font.ttf + charset ──msdf-atlas-gen──> atlas.png (mtsdf) + atlas.json ──font_builder──> ui_font.fonttxt
```

## Quick start

| | Windows | Linux |
|---|---|---|
| 1. Generate the font | `generate_ui_font.bat` | `sh generate_ui_font.sh` |
| 2. Rebuild the asset archives | `GameEditor\build.bat -full` | rebuild the GameEditor assets |

The scripts build `font_builder` if needed (`build.bat` / `build.sh`, output `..\build\font_builder\`).

The external tool **msdf-atlas-gen** (v1.4.0, MIT license) is vendored in `tools/msdf-atlas-gen/`
(its README.md describes the origin of the files), no download is needed:

* Windows: official release binary `tools/msdf-atlas-gen/windows/msdf-atlas-gen.exe`
* Linux: there is no official binary, `generate_ui_font.sh` builds it from the vendored source on the first run
  (`tools/msdf-atlas-gen/build_linux.sh`, needs `cmake g++ make libfreetype-dev libpng-dev`)
* The environment variable `MSDF_ATLAS_GEN` overrides the binary

The defaults create the current ui font of the GameEditor:

| Setting | Default |
|---------|---------|
| Font | `fonts/Inter/Inter-Light.ttf` |
| Character set | `charsets/extended_ascii.txt` |
| Output | `GameEditor/assets/themes/default/ui_font.fonttxt` + `img/ui_font_atlas.png` |
| Atlas | 48 px per em, distance range 6 px, smallest power of two atlas (currently 1024 x 512) |

## Creating a new font

```bat
generate_ui_font.bat <font.ttf> <charset.txt> <theme directory>
sh generate_ui_font.sh <font.ttf> <charset.txt> <theme directory>
```

e.g. the bolder Inter Regular (the other arguments keep their defaults):

```bat
generate_ui_font.bat fonts\Inter\Inter-Regular.ttf
```

e.g. a different font for the default theme:

```bat
generate_ui_font.bat fonts\MyFont\MyFont-Regular.ttf charsets\extended_ascii.txt ..\GameEditor\assets\themes\default
```

1. Put the font + its license into `fonts/<FontName>/`.
   **Only use fonts that may be used + embedded in commercial products** (e.g. SIL Open Font License, Apache 2.0).
2. Run `generate_ui_font.bat` with the font (and optionally another charset/theme).
3. Copy the license of the font next to the atlas (`img/ui_font_atlas.LICENSE.txt`), the license has to ship with the game.
4. Rebuild the asset archives (`build.bat -full`) and check the text in the editor (small + large text).

The names in the theme stay `ui_font.fonttxt` + `img/ui_font_atlas.png`, so the asset ids
(`AA_ID_UI_FONT_FONTTXT`, `AA_ID_UI_FONT_ATLAS_PNG`) and the theme files (`general.themetxt`) don't change.

### Character sets

A charset file lists the unicode codepoints of the atlas in the msdf-atlas-gen syntax:
single codepoints (`0x20AC`, `'A'`), ranges (`[0x20, 0x7E]`), separated by commas.

`charsets/extended_ascii.txt` = extended ASCII as it is used with utf-8 text:

* `0x20 - 0x7E` ASCII (printable)
* `0xA0 - 0xFF` Latin-1 supplement (umlauts, accents, `©`, `°`, `½`, ...)
* the printable Windows-1252 characters that are not part of Latin-1 (`€`, `…`, `–`, `—`, `‘ ’ “ ”`, `•`, `™`, `Œ œ Š š Ž ž Ÿ`, ...)

Characters that are not in the atlas are skipped when the text is rendered
(Inter has no glyph for the invisible soft hyphen `0xAD`, msdf-atlas-gen reports it as missing).
Tab (`\t` = 4 spaces) and line break (`\n`) are added by the font_builder, the renderer needs the line break glyph.

The size of the atlas grows with the number of characters (approx. 50 x 50 px per character at 48 px per em).
Large character sets (e.g. CJK) belong into the extended font of the `FontSystem`, not into the base font.

### Atlas settings

The settings are at the top of `generate_ui_font.bat` + `generate_ui_font.sh` (keep both the same):

* `SIZE` (pixels per em): the `font_size` of the `.fonttxt`. Larger = more detail for large text, bigger atlas.
* `PXRANGE` (distance range in atlas pixels): larger = cleaner edges when the text is scaled far down/up, needs more padding.

WARNING: The ui shader needs the same two values (`FONT_ATLAS_SIZE`, `FONT_ATLAS_PXRANGE` in
`GameAssets/shaders/opengl/ui/ui.fs` + `framebuffer/atlas_cache.fs`), it calculates the rendered font size from them
for the stem darkening (see below).

The `-type mtsdf` option is **required**: the ui shader (`GameAssets/shaders/opengl/ui/ui.fs`) reads the true signed
distance from the alpha channel. The RGB channels contain a multi-channel SDF that can be used for sharper corners later
(WARNING: the atlas is uploaded as an sRGB texture, the RGB channels would have to be read as linear data).

## font_builder

Converts the JSON layout of msdf-atlas-gen into the `.fonttxt` format of the engine (`cOMS/font/Font.h`).

```bat
font_builder <atlas.json> <out.fonttxt> <texture path in the .fonttxt>
```

Build: `build.bat` / `build.sh` (debug) or `build.bat -r` / `build.sh -r` (release), the exe is written to `..\build\font_builder\`.

| | Windows | Linux |
|---|---|---|
| Compiler | MSVC (Visual Studio 2022, located with vswhere) | g++ (`CXX` overrides it) |
| Architectures | x64, arm64 (= the cpu of the machine, or the target of an open developer prompt) | x86_64, aarch64 (= the cpu of the machine) |
| Debug build | `/RTC1` runtime checks | address + undefined behavior sanitizer |

font_builder is plain C++ without dependencies, the output is the same on every platform (byte by byte, the values are
rounded before printing and gcc doesn't fuse multiply-adds `-ffp-contract=off`).

## Tests

```sh
bash tests/run_tests.sh [path to font_builder]
```

Runs on Linux and on Windows (Git Bash), the default binary is `../build/font_builder/font_builder(.exe)`.
The GitHub workflow (`.github/workflows/tests.yml`) builds + tests debug and release on Windows x64/arm64 and Linux x64/arm64.

| Test data | |
|---|---|
| `tests/data/inter_16_ybottom.json`, `inter_16_ytop.json` | msdf-atlas-gen layouts of Inter Regular (ASCII + `ä` + `€`, `-size 16 -pxrange 4`), yOrigin bottom + top must give the same `.fonttxt` |
| `tests/data/minimal.json` | hand written layout, `tests/expected/minimal.fonttxt` is verified by hand |
| `tests/data/invalid_*.json` | broken layouts, font_builder has to fail |

Where msdf-atlas-gen exists (Windows: the vendored exe, otherwise `MSDF_ATLAS_GEN`) the complete pipeline is tested as well:
font -> msdf-atlas-gen -> font_builder.

After an intended change of the output, update `tests/expected/inter_16.fonttxt`:

```sh
../build/font_builder/font_builder tests/data/inter_16_ybottom.json tests/expected/inter_16.fonttxt ./img/font.png
```

The `.fonttxt` values are pixels at `font_size`, the renderer (`vertex_text_create` in `cOMS/gpuapi/RenderUtils.h`) uses them as:

| Value | Meaning | From msdf-atlas-gen (em, y-up, relative to baseline + pen) |
|-------|---------|-------------------------------------------------------------|
| `width`, `height` | quad size = size of the glyph in the atlas | `atlasBounds` right - left / top - bottom |
| `offset_x` | added to the pen before the quad | `planeBounds.left * size` |
| `offset_y` | bottom of the quad above the **bottom of the line box** | `baseline + planeBounds.bottom * size` |
| `advance_x` | gap **after** the quad (pen moves by `offset_x + width + advance_x`) | `advance * size - offset_x - width` |
| `uv_x`, `uv_y` | top left corner in the atlas, y-down | `atlasBounds.left`, `image_height - atlasBounds.top` |

`baseline` = `(-descender + line gap / 2) * size`: the baseline sits inside of the line box, so descenders
(`g`, `p`, `y`) stay inside the line. `line_height` = `lineHeight * size`.

WARNING: The loader has no comment support in the header, `glyph_count` must be the last header line and the
texture path must be shorter than 32 characters (`Font::texture_name`).

## Current font

**Inter** (Light, v4.1) by The Inter Project Authors, https://rsms.me/inter/ -
SIL Open Font License 1.1 (`fonts/Inter/OFL.txt`): free for commercial use, may be embedded and bundled with the game.

`fonts/Inter/` contains Light (default) and Regular (bolder). Very thin weights get faint in small text (< 13 px)
because the strokes become thinner than a pixel -> use Regular if small text is hard to read.

How bold the text looks also depends on the ui shader (`GameAssets/shaders/opengl/ui/ui.fs`):

* Anti-aliasing: the edge is smoothed over 1 screen pixel centered on the outline (threshold 0.5 of the distance field).
  A wider band or a lower threshold makes every font look bolder.
* Stem darkening (`STEM_DARKENING_*` in the shader): makes the outline of small text (< 20 px) up to
  `STEM_DARKENING_MAX_PX` screen pixels thicker per side. Currently 0 (off), > 0 makes small text bolder (e.g. 0.12).
* The scale of the distance field (screen pixels per atlas pixel) is calculated from the texture coordinates, not from
  the derivatives of the distance: across strokes thinner than 2 pixels the distance derivatives are ~0 and thin strokes
  (e.g. the stem of an `l`) vanished completely.
