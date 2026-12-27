/**
 * FontBuilder: converts an msdf-atlas-gen atlas (JSON layout + PNG image) into the .fonttxt format of the engine
 *
 * Usage:
 *      font_builder <atlas.json> <out.fonttxt> <texture path written into the .fonttxt>
 *
 *      e.g. font_builder ui_font.json ../GameEditor/assets/themes/default/ui_font.fonttxt ./img/ui_font_atlas.png
 *
 * The atlas must be generated with msdf-atlas-gen and these options (generate_ui_font.bat does that):
 *      -type mtsdf     the ui shader reads the signed distance from the ALPHA channel
 *      -json           layout + font metrics (em units for the metrics/plane bounds, pixels for the atlas bounds)
 *
 * OUTPUT FORMAT (documented in cOMS/font/Font.h, the engine reads it with font_from_file_txt)
 *
 *      texture: ./img/ui_font_atlas.png
 *      font_size: 48
 *      line_height: 58.0781
 *      image_width: 1024
 *      image_height: 512
 *      glyph_count: 219
 *      <codepoint> <width> <height> <offset_x> <offset_y> <advance_x> <uv_x> <uv_y> // comment
 *
 * All values are pixels at font_size. The renderer (vertex_text_create in cOMS/gpuapi/RenderUtils.h) uses them as:
 *      pen_x += offset_x                               quad: x = [pen_x, pen_x + width]
 *      quad:  y = [line_bottom + offset_y, line_bottom + offset_y + height]     (y-up, line_bottom = top - line_height)
 *      pen_x += width + advance_x                      -> advance_x is the gap AFTER the quad, not the font advance
 *      uv:    top left corner in atlas pixels, y-down (the loader normalizes + flips them for the gpu api)
 *
 * The conversion from the msdf-atlas-gen metrics (em, y-up, relative to the baseline + pen position):
 *      offset_x  = plane.left * size
 *      advance_x = advance * size - offset_x - width
 *      offset_y  = baseline + plane.bottom * size      baseline = distance line bottom -> baseline (descender + half line gap)
 *      width     = atlas.right - atlas.left            (= (plane.right - plane.left) * size)
 *      height    = atlas.top - atlas.bottom
 *      uv_x      = atlas.left
 *      uv_y      = image_height - atlas.top            (yOrigin bottom, the format is y-down)
 *
 * WARNING: The loader has no comment support in the header and the glyph lines must match glyph_count exactly.
 *
 * @copyright Jingga
 * @license   OMS License 2.0
 * @link      https://jingga.app
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// Same limit as the engine loader (int16 glyph indices, the high bit selects the extended font)
#define FONT_BUILDER_MAX_GLYPHS 8191

// Tab = 4 spaces (msdf-atlas-gen has no glyph for control characters)
#define FONT_BUILDER_TAB_SPACES 4

// Max. length of the texture path (Font::texture_name is char[32] incl. \0)
#define FONT_BUILDER_TEXTURE_MAX 31

struct FontBuilderGlyph {
    unsigned int codepoint;

    // em
    double advance;

    // em, y-up, relative to the baseline + pen position
    bool has_bounds;
    double plane_left, plane_bottom, plane_right, plane_top;

    // atlas pixels, y-up (yOrigin bottom) or y-down (yOrigin top)
    double atlas_left, atlas_bottom, atlas_right, atlas_top;
};

// Minimal JSON helpers
// The input is the machine generated JSON of msdf-atlas-gen -> only the parts we need are parsed
////////////////////////////////////////////////////////////////

static const char* json_skip_space(const char* p, const char* const end)
{
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) {
        ++p;
    }

    return p;
}

/**
 * End of the JSON value that starts at p (object, array, string or literal)
 *
 * @return const char* Position after the value, NULL on malformed input
 */
static const char* json_value_end(const char* p, const char* const end)
{
    p = json_skip_space(p, end);
    if (p >= end) {
        return NULL;
    }

    if (*p == '{' || *p == '[') {
        int depth = 0;
        bool in_string = false;

        for (; p < end; ++p) {
            if (in_string) {
                if (*p == '\\') {
                    ++p;
                } else if (*p == '"') {
                    in_string = false;
                }

                continue;
            }

            if (*p == '"') {
                in_string = true;
            } else if (*p == '{' || *p == '[') {
                ++depth;
            } else if (*p == '}' || *p == ']') {
                if (--depth == 0) {
                    return p + 1;
                }
            }
        }

        return NULL;
    }

    if (*p == '"') {
        for (++p; p < end; ++p) {
            if (*p == '\\') {
                ++p;
            } else if (*p == '"') {
                return p + 1;
            }
        }

        return NULL;
    }

    // Number / true / false / null
    while (p < end && *p != ',' && *p != '}' && *p != ']') {
        ++p;
    }

    return p;
}

/**
 * Finds a direct member of the object that starts at begin (members of nested objects are skipped)
 *
 * @return const char* Start of the value, NULL if the member doesn't exist
 */
static const char* json_member(const char* const begin, const char* const end, const char* const key)
{
    const size_t key_length = strlen(key);

    const char* p = json_skip_space(begin, end);
    if (p >= end || *p != '{') {
        return NULL;
    }

    ++p;
    while (p < end) {
        p = json_skip_space(p, end);
        if (p >= end || *p == '}') {
            return NULL;
        }

        if (*p == ',') {
            ++p;
            continue;
        }

        if (*p != '"') {
            return NULL;
        }

        // Member name
        const char* const name = p + 1;
        const char* const name_end = json_value_end(p, end);
        if (!name_end) {
            return NULL;
        }

        p = json_skip_space(name_end, end);
        if (p >= end || *p != ':') {
            return NULL;
        }

        p = json_skip_space(p + 1, end);

        if ((size_t) (name_end - 1 - name) == key_length && memcmp(name, key, key_length) == 0) {
            return p;
        }

        // Skip the value of the other member
        p = json_value_end(p, end);
        if (!p) {
            return NULL;
        }
    }

    return NULL;
}

static bool json_number(const char* const begin, const char* const end, const char* const key, double* const out)
{
    const char* const value = json_member(begin, end, key);
    if (!value) {
        return false;
    }

    char* parse_end;
    *out = strtod(value, &parse_end);

    return parse_end != value;
}

static bool json_string(const char* const begin, const char* const end, const char* const key, char* const out, size_t out_size)
{
    const char* const value = json_member(begin, end, key);
    if (!value || *value != '"') {
        return false;
    }

    const char* const value_end = json_value_end(value, end);
    if (!value_end) {
        return false;
    }

    const size_t length = (size_t) (value_end - value - 2);
    if (length + 1 > out_size) {
        return false;
    }

    memcpy(out, value + 1, length);
    out[length] = '\0';

    return true;
}

/**
 * Object/array value of a member
 *
 * @return bool false if the member doesn't exist
 */
static bool json_child(const char* const begin, const char* const end, const char* const key, const char** const child_begin, const char** const child_end)
{
    const char* const value = json_member(begin, end, key);
    if (!value || (*value != '{' && *value != '[')) {
        return false;
    }

    *child_begin = value;
    *child_end = json_value_end(value, end);

    return *child_end != NULL;
}

static bool json_bounds(
    const char* const begin, const char* const end, const char* const key,
    double* const left, double* const bottom, double* const right, double* const top
)
{
    const char* child_begin;
    const char* child_end;
    if (!json_child(begin, end, key, &child_begin, &child_end)) {
        return false;
    }

    return json_number(child_begin, child_end, "left", left)
        && json_number(child_begin, child_end, "bottom", bottom)
        && json_number(child_begin, child_end, "right", right)
        && json_number(child_begin, child_end, "top", top);
}

// Output helpers
////////////////////////////////////////////////////////////////

/**
 * Rounds to the 4 decimals of the output
 *
 * printf rounds exact ties (e.g. -0.65625) differently depending on the C runtime (glibc/ucrt: to even,
 * mingw/msvcrt: away from zero) -> rounded here, the printed value is no tie anymore and the .fonttxt is
 * the same on every platform (the tests compare the output byte by byte)
 */
static double round4(double value)
{
    const double rounded = round(value * 10000.0) / 10000.0;

    // No "-0.0000"
    return rounded == 0.0 ? 0.0 : rounded;
}

static int glyph_compare(const void* a, const void* b)
{
    const unsigned int ca = ((const FontBuilderGlyph *) a)->codepoint;
    const unsigned int cb = ((const FontBuilderGlyph *) b)->codepoint;

    return ca < cb ? -1 : (ca > cb ? 1 : 0);
}

/**
 * Utf-8 of a codepoint for the comment at the end of a glyph line (control characters are not printed)
 */
static void glyph_comment(unsigned int codepoint, char* const out)
{
    if (codepoint < 0x20 || (codepoint >= 0x7F && codepoint < 0xA0)) {
        out[0] = '\0';
    } else if (codepoint < 0x80) {
        out[0] = (char) codepoint;
        out[1] = '\0';
    } else if (codepoint < 0x800) {
        out[0] = (char) (0xC0 | (codepoint >> 6));
        out[1] = (char) (0x80 | (codepoint & 0x3F));
        out[2] = '\0';
    } else if (codepoint < 0x10000) {
        out[0] = (char) (0xE0 | (codepoint >> 12));
        out[1] = (char) (0x80 | ((codepoint >> 6) & 0x3F));
        out[2] = (char) (0x80 | (codepoint & 0x3F));
        out[3] = '\0';
    } else {
        out[0] = (char) (0xF0 | (codepoint >> 18));
        out[1] = (char) (0x80 | ((codepoint >> 12) & 0x3F));
        out[2] = (char) (0x80 | ((codepoint >> 6) & 0x3F));
        out[3] = (char) (0x80 | (codepoint & 0x3F));
        out[4] = '\0';
    }
}

static char* file_read_all(const char* const path, size_t* const size)
{
    FILE* const file = fopen(path, "rb");
    if (!file) {
        return NULL;
    }

    fseek(file, 0, SEEK_END);
    const long length = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (length < 0) {
        fclose(file);
        return NULL;
    }

    char* const data = (char *) malloc((size_t) length + 1);
    if (!data) {
        fclose(file);
        return NULL;
    }

    *size = fread(data, 1, (size_t) length, file);
    data[*size] = '\0';
    fclose(file);

    return data;
}

int main(int argc, char* argv[])
{
    if (argc < 4) {
        fprintf(stderr, "Usage: %s <atlas.json> <out.fonttxt> <texture path in the .fonttxt>\n", argv[0]);
        fprintf(stderr, "       The atlas has to be generated by msdf-atlas-gen with -type mtsdf -json (the README.md contains the full command)\n");

        return EXIT_FAILURE;
    }

    const char* const json_path = argv[1];
    const char* const out_path = argv[2];
    const char* const texture_path = argv[3];

    if (strlen(texture_path) > FONT_BUILDER_TEXTURE_MAX) {
        fprintf(stderr, "The texture path \"%s\" is too long (max. %d characters, Font::texture_name)\n", texture_path, FONT_BUILDER_TEXTURE_MAX);

        return EXIT_FAILURE;
    }

    size_t json_size = 0;
    char* const json = file_read_all(json_path, &json_size);
    if (!json) {
        fprintf(stderr, "Couldn't read %s\n", json_path);

        return EXIT_FAILURE;
    }

    const char* const json_end = json + json_size;

    // Atlas
    const char* atlas_begin;
    const char* atlas_end;
    double size = 0.0;
    double image_width = 0.0;
    double image_height = 0.0;
    char type[32] = {};
    char y_origin[16] = "bottom";

    if (!json_child(json, json_end, "atlas", &atlas_begin, &atlas_end)
        || !json_number(atlas_begin, atlas_end, "size", &size)
        || !json_number(atlas_begin, atlas_end, "width", &image_width)
        || !json_number(atlas_begin, atlas_end, "height", &image_height)
        || !json_string(atlas_begin, atlas_end, "type", type, sizeof(type))
    ) {
        fprintf(stderr, "%s is not an msdf-atlas-gen JSON layout (missing atlas size/width/height/type)\n", json_path);

        return EXIT_FAILURE;
    }

    json_string(atlas_begin, atlas_end, "yOrigin", y_origin, sizeof(y_origin));
    const bool y_origin_top = strcmp(y_origin, "top") == 0;

    // The shader reads the distance from the alpha channel, only mtsdf has a true sdf in alpha
    if (strcmp(type, "mtsdf") != 0) {
        fprintf(stderr, "Warning: atlas type \"%s\", the ui shader expects \"mtsdf\" (distance in the alpha channel)\n", type);
    }

    // Font metrics (em)
    const char* metrics_begin;
    const char* metrics_end;
    double line_height_em = 0.0;
    double ascender = 0.0;
    double descender = 0.0;
    if (!json_child(json, json_end, "metrics", &metrics_begin, &metrics_end)
        || !json_number(metrics_begin, metrics_end, "lineHeight", &line_height_em)
        || !json_number(metrics_begin, metrics_end, "ascender", &ascender)
        || !json_number(metrics_begin, metrics_end, "descender", &descender)
    ) {
        fprintf(stderr, "%s has no font metrics (lineHeight/ascender/descender)\n", json_path);

        return EXIT_FAILURE;
    }

    // yOrigin top: msdf-atlas-gen also flips the sign of the vertical metrics -> back to y-up
    if (y_origin_top) {
        ascender = -ascender;
        descender = -descender;
    }

    // The plane bounds + metrics must be in em (msdf-atlas-gen default)
    double em_size = 1.0;
    json_number(metrics_begin, metrics_end, "emSize", &em_size);
    if (em_size != 1.0) {
        fprintf(stderr, "Unsupported emSize %f (the metrics must be em normalized, msdf-atlas-gen default)\n", em_size);

        return EXIT_FAILURE;
    }

    // Glyphs
    const char* glyphs_begin;
    const char* glyphs_end;
    if (!json_child(json, json_end, "glyphs", &glyphs_begin, &glyphs_end)) {
        fprintf(stderr, "%s has no glyphs\n", json_path);

        return EXIT_FAILURE;
    }

    // + tab + newline
    FontBuilderGlyph* const glyphs = (FontBuilderGlyph *) calloc(FONT_BUILDER_MAX_GLYPHS + 2, sizeof(FontBuilderGlyph));
    if (!glyphs) {
        return EXIT_FAILURE;
    }

    int glyph_count = 0;
    double space_advance = 0.0;
    bool has_tab = false;
    bool has_newline = false;

    const char* p = glyphs_begin + 1;
    while (p < glyphs_end) {
        while (p < glyphs_end && *p != '{' && *p != ']') {
            ++p;
        }

        if (p >= glyphs_end || *p == ']') {
            break;
        }

        const char* const glyph_end = json_value_end(p, glyphs_end);
        if (!glyph_end) {
            fprintf(stderr, "Malformed glyph in %s\n", json_path);

            return EXIT_FAILURE;
        }

        if (glyph_count >= FONT_BUILDER_MAX_GLYPHS) {
            fprintf(stderr, "Too many glyphs (max. %d)\n", FONT_BUILDER_MAX_GLYPHS);

            return EXIT_FAILURE;
        }

        FontBuilderGlyph* const glyph = &glyphs[glyph_count];

        double codepoint;
        if (!json_number(p, glyph_end, "unicode", &codepoint)) {
            fprintf(stderr, "Glyph without unicode in %s (generate the atlas with -charset/-chars, not -glyphset)\n", json_path);

            return EXIT_FAILURE;
        }

        glyph->codepoint = (unsigned int) codepoint;
        json_number(p, glyph_end, "advance", &glyph->advance);

        glyph->has_bounds = json_bounds(p, glyph_end, "planeBounds", &glyph->plane_left, &glyph->plane_bottom, &glyph->plane_right, &glyph->plane_top)
            && json_bounds(p, glyph_end, "atlasBounds", &glyph->atlas_left, &glyph->atlas_bottom, &glyph->atlas_right, &glyph->atlas_top);

        if (glyph->codepoint == ' ') {
            space_advance = glyph->advance;
        }

        has_tab |= glyph->codepoint == '\t';
        has_newline |= glyph->codepoint == '\n';

        ++glyph_count;
        p = glyph_end;
    }

    // The renderer finds the line breaks through the glyph of '\n' (FontSystem::newline_id)
    if (!has_tab) {
        FontBuilderGlyph* const tab = &glyphs[glyph_count++];
        tab->codepoint = '\t';
        tab->advance = space_advance * FONT_BUILDER_TAB_SPACES;
    }

    if (!has_newline) {
        FontBuilderGlyph* const newline = &glyphs[glyph_count++];
        newline->codepoint = '\n';
    }

    // The loader requires ascending codepoints (binary search / Eytzinger order)
    qsort(glyphs, (size_t) glyph_count, sizeof(FontBuilderGlyph), glyph_compare);

    for (int i = 1; i < glyph_count; ++i) {
        if (glyphs[i].codepoint == glyphs[i - 1].codepoint) {
            fprintf(stderr, "Duplicate codepoint U+%04X\n", glyphs[i].codepoint);

            return EXIT_FAILURE;
        }
    }

    // Vertical layout: the renderer positions the glyphs relative to the BOTTOM of the line box
    // -> the baseline sits above the descender, the line gap is split above/below the text
    const double line_height = line_height_em * size;
    const double line_gap = line_height_em - (ascender - descender);
    const double baseline = (-descender + line_gap * 0.5) * size;

    FILE* const out = fopen(out_path, "wb");
    if (!out) {
        fprintf(stderr, "Couldn't write %s\n", out_path);

        return EXIT_FAILURE;
    }

    // WARNING: No comments/empty lines in the header, glyph_count must be the last header line, font_from_file_txt starts to read the glyphs after it
    fprintf(out,
        "texture: %s\n"
        "font_size: %d\n"
        "line_height: %.4f\n"
        "image_width: %d\n"
        "image_height: %d\n"
        "glyph_count: %d\n",
        texture_path,
        (int) size,
        round4(line_height),
        (int) image_width,
        (int) image_height,
        glyph_count
    );

    for (int i = 0; i < glyph_count; ++i) {
        const FontBuilderGlyph* const glyph = &glyphs[i];

        double width = 0.0;
        double height = 0.0;
        double offset_x = 0.0;
        double offset_y = 0.0;
        double uv_x = 0.0;
        double uv_y = 0.0;

        if (glyph->has_bounds) {
            width = glyph->atlas_right - glyph->atlas_left;

            // yOrigin top: msdf-atlas-gen flips the y axis of the atlas bounds + plane bounds (bottom > top)
            height = y_origin_top
                ? glyph->atlas_bottom - glyph->atlas_top
                : glyph->atlas_top - glyph->atlas_bottom;

            offset_x = glyph->plane_left * size;
            offset_y = baseline + (y_origin_top ? -glyph->plane_bottom : glyph->plane_bottom) * size;

            uv_x = glyph->atlas_left;
            uv_y = y_origin_top ? glyph->atlas_top : image_height - glyph->atlas_top;
        }

        // The renderer advances by offset_x + width + advance_x
        const double advance_x = glyph->advance * size - offset_x - width;

        char comment[8];
        glyph_comment(glyph->codepoint, comment);

        fprintf(out,
            "%u %.4f %.4f %.4f %.4f %.4f %.4f %.4f // U+%04X %s\n",
            glyph->codepoint,
            round4(width), round4(height),
            round4(offset_x), round4(offset_y),
            round4(advance_x),
            round4(uv_x), round4(uv_y),
            glyph->codepoint, comment
        );
    }

    fclose(out);

    printf(
        "Wrote %s: %d glyphs, font size %d, line height %.2f, atlas %dx%d (%s)\n",
        out_path, glyph_count, (int) size, line_height, (int) image_width, (int) image_height, type
    );

    free(glyphs);
    free(json);

    return EXIT_SUCCESS;
}
