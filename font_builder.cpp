#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../cOMS/stdlib/Stdlib.h"
#include "../cOMS/utils/StringUtils.h"
#include "../cOMS/image/Image.cpp"

// C:\Users\spl1nes\Documents\msdf-atlas-gen\msdf-atlas-gen.exe -font C:\Windows\Fonts\arial.ttf -size 16 -type mtsdf -format png -dimensions 512 512 -imageout default.png -csv default.csv

struct MSDF {
    uint32 codepoint;
    f32 advance_x;
    f32 offset_x;
    f32 offset_y;
    f32 x1;
    f32 y1;
    f32 x2;
    f32 y2;
};

int main(int argc, char *argv[])
{
    if (argc < 3) {
        // the png must be in the same directory as the .csv
        fprintf(stderr, "Usage: %s <*.csv> <font_size>\n", argv[0]);
        return EXIT_FAILURE;
    }

    char csv_path[PATH_MAX_LENGTH];
    build_path(argv[0], argv[1], csv_path);

    char png_path[PATH_MAX_LENGTH];
    str_copy(png_path, csv_path);
    char* extension = strrchr(png_path, '.');
    ++extension;
    memcpy(extension, "png", sizeof("png"));
    relative_to_absolute(png_path);

    char atlas_path[PATH_MAX_LENGTH];
    str_copy(atlas_path, csv_path);
    extension = strrchr(atlas_path, '.');
    ++extension;
    memcpy(extension, "fonttxt", sizeof("fonttxt"));
    relative_to_absolute(atlas_path);

    // Required to get the image dimensions
    Image png = {0};
    image_header_from_file(&png, png_path);

    char* atlastxt = (char *) malloc(16 * MEGABYTE);
    char* out = atlastxt;

    char image_name[PATH_MAX_LENGTH];
    str_copy(image_name, png_path);
    char* fname = filename(image_name);
    extension = strrchr(fname, '.');
    *extension = '\0';

    FileBody in = {0};
    in.content = (byte *) malloc(16 * MEGABYTE);
    in.size = 16 * MEGABYTE;
    file_read(csv_path, &in);
    char* pos = (char *) in.content;

    MSDF* msdf_data = (MSDF *) malloc(10000 * sizeof(MSDF));

    f32 line_height = 0.0f;

    int glyph_count = 0;
    while (*pos) {
        pos = str_skip_empty(pos);
        if (*pos == '\0') {
            break;
        }

        if (glyph_count >= MAX_GLYPHS) {
            fprintf(stderr, "Too many glyphs in %s (max %d), truncating\n", csv_path, MAX_GLYPHS);
            break;
        }

        msdf_data[glyph_count].codepoint = (uint32) str_to_int(pos, &pos);
        msdf_data[glyph_count].advance_x = str_to_float(++pos, &pos);
        msdf_data[glyph_count].offset_x = str_to_float(++pos, &pos);
        msdf_data[glyph_count].offset_y = str_to_float(++pos, &pos);

        // offset_right
        str_to_float(++pos, &pos);

        // offset_top
        str_to_float(++pos, &pos);

        msdf_data[glyph_count].x1 = str_to_float(++pos, &pos);
        msdf_data[glyph_count].y1 = str_to_float(++pos, &pos);

        msdf_data[glyph_count].x2 = str_to_float(++pos, &pos);
        msdf_data[glyph_count].y2 = str_to_float(++pos, &pos);

        if (line_height < msdf_data[glyph_count].y2 - msdf_data[glyph_count].y1 + msdf_data[glyph_count].offset_y) {
            line_height = msdf_data[glyph_count].y2 - msdf_data[glyph_count].y1 + msdf_data[glyph_count].offset_y;
        }

        ++glyph_count;
    }

    sprintf_fast(out,
        "texture: ./%s.png\n"
        "font_size: %d\n"
        "line_height: %f\n"
        "image_width: %d\n"
        "image_height: %d\n"
        "glyph_count: %d\n",
        fname,
        (int32) str_to_int(argv[2]), line_height,
        png.width, png.height,
        glyph_count
    );

    out += str_length(out);

    for (int i = 0; i < glyph_count; ++i) {
        sprintf_fast(out,
            "%d %f %f %f %f %f %f %f\n",
            msdf_data[i].codepoint,
            msdf_data[i].x2 - msdf_data[i].x1,
            msdf_data[i].y2 - msdf_data[i].y1,
            msdf_data[i].offset_x,
            msdf_data[i].offset_y,
            msdf_data[i].advance_x,
            msdf_data[i].x1,
            msdf_data[i].y1
        );

        out += str_length(out);
    }

    FileBody out_file = {0};
    out_file.content = (byte *) atlastxt;
    out_file.size = strlen(atlastxt);

    file_write(atlas_path, &out_file);
}
