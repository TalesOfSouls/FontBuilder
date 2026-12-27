@echo off
REM Generates the ui font of the GameEditor
REM
REM msdf-atlas-gen renders the font (.ttf) + charset into a mtsdf atlas (.png) with a layout file (.json).
REM The font_builder converts the layout to .fonttxt (format of cOMS/font/Font.h) and at the end the
REM .fonttxt + .png are copied into the theme of the GameEditor.
REM
REM Usage: generate_ui_font.bat [font.ttf] [charset.txt] [theme directory]
REM     defaults: fonts\Inter\Inter-Light.ttf, charsets\extended_ascii.txt, ..\GameEditor\assets\themes\default
REM
REM msdf-atlas-gen: vendored in tools\msdf-atlas-gen (v1.4.0, MIT license), MSDF_ATLAS_GEN overrides the exe

setlocal enabledelayedexpansion

set "SCRIPT_DIR=%~dp0"

set "FONT=%~1"
if "%FONT%"=="" set "FONT=%SCRIPT_DIR%fonts\Inter\Inter-Light.ttf"

set "CHARSET=%~2"
if "%CHARSET%"=="" set "CHARSET=%SCRIPT_DIR%charsets\extended_ascii.txt"

set "THEME_DIR=%~3"
if "%THEME_DIR%"=="" set "THEME_DIR=%SCRIPT_DIR%..\GameEditor\assets\themes\default"

if "%MSDF_ATLAS_GEN%"=="" set "MSDF_ATLAS_GEN=%SCRIPT_DIR%tools\msdf-atlas-gen\windows\msdf-atlas-gen.exe"

set "FONT_BUILDER=%SCRIPT_DIR%..\build\font_builder\font_builder.exe"

REM Atlas settings
REM     SIZE:    pixels per em in the atlas = font_size of the .fonttxt
REM     PXRANGE: distance range in atlas pixels, larger = sharper when scaled down/up a lot (costs atlas space)
REM WARNING: The ui shader needs the same values (FONT_ATLAS_SIZE, FONT_ATLAS_PXRANGE in GameAssets/shaders/opengl/ui/ui.fs + framebuffer/atlas_cache.fs)
set "SIZE=48"
set "PXRANGE=6"

REM Names inside of the theme (the .fonttxt references the texture relative to the theme directory)
REM WARNING: The texture path must be < 32 characters (Font::texture_name)
set "FONT_FILE=ui_font.fonttxt"
set "TEXTURE_FILE=img\ui_font_atlas.png"
set "TEXTURE_REF=./img/ui_font_atlas.png"

if not exist "%MSDF_ATLAS_GEN%" (
    echo ERROR: msdf-atlas-gen not found: "%MSDF_ATLAS_GEN%"
    echo        It is vendored in tools\msdf-atlas-gen\windows ^(tools\msdf-atlas-gen\README.md describes where it comes from^)
    exit /b 1
)

if not exist "%FONT%" (
    echo ERROR: font not found: "%FONT%"
    exit /b 1
)

if not exist "%CHARSET%" (
    echo ERROR: charset not found: "%CHARSET%"
    exit /b 1
)

if not exist "%THEME_DIR%" (
    echo ERROR: theme directory not found: "%THEME_DIR%"
    exit /b 1
)

REM Build the font_builder if necessary
if not exist "%FONT_BUILDER%" (
    pushd "%SCRIPT_DIR%"
    call "%SCRIPT_DIR%build.bat" -r
    popd
    if not exist "%FONT_BUILDER%" (
        echo ERROR: font_builder build failed
        exit /b 1
    )
)

set "WORK_DIR=%TEMP%\font_builder_%RANDOM%"
mkdir "%WORK_DIR%"

REM Create the atlas image and its layout
REM     -type mtsdf: the ui shader reads the true signed distance from the alpha channel (GameAssets/shaders/opengl/ui/ui.fs)
REM     -potr:       smallest power of two atlas that fits all glyphs
"%MSDF_ATLAS_GEN%" -font "%FONT%" -charset "%CHARSET%" -type mtsdf -format png -size %SIZE% -pxrange %PXRANGE% -potr -imageout "%WORK_DIR%\ui_font.png" -json "%WORK_DIR%\ui_font.json"
if errorlevel 1 (
    echo ERROR: msdf-atlas-gen failed
    rmdir /s /q "%WORK_DIR%"
    exit /b 1
)

REM Convert the layout to our own font format
"%FONT_BUILDER%" "%WORK_DIR%\ui_font.json" "%WORK_DIR%\%FONT_FILE%" "%TEXTURE_REF%"
if errorlevel 1 (
    echo ERROR: font_builder failed
    rmdir /s /q "%WORK_DIR%"
    exit /b 1
)

REM Copy the result into the theme of the GameEditor
copy /y "%WORK_DIR%\%FONT_FILE%" "%THEME_DIR%\%FONT_FILE%" > NUL
copy /y "%WORK_DIR%\ui_font.png" "%THEME_DIR%\%TEXTURE_FILE%" > NUL

rmdir /s /q "%WORK_DIR%"

echo Font written to "%THEME_DIR%\%FONT_FILE%" + "%THEME_DIR%\%TEXTURE_FILE%"
echo Rebuild the asset archives: GameEditor\build.bat -full

endlocal
exit /b 0
