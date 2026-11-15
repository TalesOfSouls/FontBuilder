# msdf-atlas-gen (vendored)

External tool that creates the SDF font atlases (@see ../../README.md). It is vendored here so the font pipeline
doesn't depend on a download that may disappear.

| | |
|---|---|
| Project | https://github.com/Chlumsky/msdf-atlas-gen by Viktor Chlumsky |
| Version | v1.4.0 (tag `v1.4`, commit `2ede254`) |
| Submodules | `msdfgen` v1.13.0 (commit `1874bcf`), `artery-font-format` v1.1 (commit `af79386`) |
| License | MIT (`LICENSE.txt`, the submodules are MIT as well: `source/msdfgen/LICENSE.txt`, `source/artery-font-format/LICENSE.txt`) |

## Contents

* `windows/msdf-atlas-gen.exe` - official release binary (`msdf-atlas-gen-1.4-win64.zip`, built with vcpkg + Skia)
* `linux/msdf-atlas-gen` - built from `source/` with `build_linux.sh` (there is no official Linux release)
* `source/` - complete source of the version above incl. the submodules (without the `.git` directories)
* `build_linux.sh` - builds the Linux binary from `source/`

## Linux

```sh
sudo apt install cmake g++ make libfreetype-dev libpng-dev
./build_linux.sh
```

The Linux build doesn't use vcpkg + Skia. Skia only cleans up non-compliant glyph geometry (e.g. overlapping contours)
of some fonts, regular fonts produce the same atlas.

## Windows from source

Only needed if the release binary doesn't work anymore. The official build uses vcpkg (freetype, libpng, skia):

```bat
cmake -S source -B build -A x64 -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake
cmake --build build --config Release
```

Without vcpkg + Skia: `-DMSDF_ATLAS_USE_VCPKG=OFF -DMSDF_ATLAS_USE_SKIA=OFF` (freetype + libpng must be installed).

## Updating

1. Download the new release (`msdf-atlas-gen-<version>-win64.zip`) and replace `windows/msdf-atlas-gen.exe`.
2. Replace `source/` with the source of the same tag incl. submodules:
   `git clone --depth 1 --branch <tag> --recurse-submodules https://github.com/Chlumsky/msdf-atlas-gen.git` (remove the `.git` directories).
3. Rebuild the Linux binary (`build_linux.sh`) and update the version table above.
4. Regenerate the fonts and check the text in the editor.
