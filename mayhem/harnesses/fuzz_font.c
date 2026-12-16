/*
 * TrueType/OpenType/TTC font bytes through plutovg_font_face_load_from_data
 * (bundled stb_truetype + plutovg-font.c glyph cache), then metrics, glyph
 * paths, text extents and fill/stroke text on a small canvas.
 * Input layout: 1 byte ttc index, 1 byte size, 1 byte encoding, 1 byte text
 * length N, N bytes text, rest = font file.
 */
#include <plutovg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if(size < 4 || size > 0x7fffffff)
        return -1;
    int ttcindex = data[0] % 4;
    float fsize = 1.0f + data[1] / 4.0f;
    plutovg_text_encoding_t enc = (plutovg_text_encoding_t)(data[2] % 4);
    size_t tlen = data[3];
    data += 4;
    size -= 4;
    if(tlen > size)
        tlen = size;
    /* Exact-size copy of the text so iterator over-reads hit ASan. */
    uint8_t* text = malloc(tlen ? tlen : 1);
    if(text == NULL)
        return 0;
    memcpy(text, data, tlen);
    data += tlen;
    size -= tlen;
    if(size == 0) {
        free(text);
        return 0;
    }

    void* font = malloc(size);
    if(font == NULL) {
        free(text);
        return 0;
    }
    memcpy(font, data, size);
    /* The face keeps the buffer and releases it through destroy_func (also on failure). */
    plutovg_font_face_t* face = plutovg_font_face_load_from_data(font, (unsigned int)size, ttcindex, free, font);
    if(face == NULL) {
        free(text);
        return 0;
    }
    /* Text lengths are counted in code units of the encoding, not bytes. */
    int units = (int)tlen;
    if(enc == PLUTOVG_TEXT_ENCODING_UTF16)
        units = (int)(tlen / 2);
    else if(enc == PLUTOVG_TEXT_ENCODING_UTF32)
        units = (int)(tlen / 4);

    float ascent, descent, line_gap;
    plutovg_rect_t extents;
    plutovg_font_face_get_metrics(face, fsize, &ascent, &descent, &line_gap, &extents);
    (void)plutovg_font_face_text_extents(face, fsize, text, units, enc, &extents);

    plutovg_text_iterator_t it;
    plutovg_text_iterator_init(&it, text, units, enc);
    plutovg_path_t* path = plutovg_path_create();
    int n = 0;
    while(plutovg_text_iterator_has_next(&it) && n++ < 32) {
        plutovg_codepoint_t cp = plutovg_text_iterator_next(&it);
        float adv, lsb;
        plutovg_font_face_get_glyph_metrics(face, fsize, cp, &adv, &lsb, &extents);
        plutovg_font_face_get_glyph_path(face, fsize, 0, 0, cp, path);
    }
    plutovg_path_destroy(path);

    plutovg_surface_t* surface = plutovg_surface_create(96, 64);
    if(surface) {
        plutovg_canvas_t* canvas = plutovg_canvas_create(surface);
        plutovg_canvas_set_font(canvas, face, fsize);
        plutovg_canvas_set_rgb(canvas, 0, 0, 0);
        plutovg_canvas_fill_text(canvas, text, units, enc, 2, 40);
        plutovg_canvas_set_line_width(canvas, 1.5f);
        plutovg_canvas_stroke_text(canvas, text, units, enc, 2, 20);
        plutovg_canvas_destroy(canvas);
        plutovg_surface_destroy(surface);
    }
    plutovg_font_face_destroy(face);
    free(text);
    return 0;
}
