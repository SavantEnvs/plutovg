/*
 * Known-answer functional tests for plutovg (upstream ships no test suite).
 * Each check prints "PASS <name>" or "FAIL <name>"; mayhem/test.sh counts them
 * and requires the exact expected number of PASS lines.
 * Usage: plutovg-selftest <path to smiley.png>
 */
#include <math.h>
#include <plutovg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void check(int ok, const char* name)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if(!ok)
        failures++;
}

static int near(float a, float b) { return fabsf(a - b) < 1e-3f; }

static unsigned int pixel(plutovg_surface_t* s, int x, int y)
{
    const unsigned char* d = plutovg_surface_get_data(s);
    const unsigned int* row = (const unsigned int*)(d + y * plutovg_surface_get_stride(s));
    return row[x];
}

typedef struct {
    unsigned char* buf;
    size_t len;
} sink_t;

static void sink_write(void* closure, void* data, int size)
{
    sink_t* s = closure;
    s->buf = realloc(s->buf, s->len + size);
    memcpy(s->buf + s->len, data, size);
    s->len += size;
}

int main(int argc, char** argv)
{
    if(argc < 2) {
        fprintf(stderr, "usage: %s smiley.png\n", argv[0]);
        return 2;
    }

    /* color parser */
    plutovg_color_t c;
    check(plutovg_color_parse(&c, "#ff8000", -1) == 7 && plutovg_color_to_rgba32(&c) == 0xff8000ffu, "color_hex");
    check(plutovg_color_parse(&c, "rgb(0, 128, 255)", -1) > 0 && plutovg_color_to_argb32(&c) == 0xff0080ffu, "color_rgb");
    check(plutovg_color_parse(&c, "red", -1) == 3 && plutovg_color_to_rgba32(&c) == 0xff0000ffu, "color_named");
    check(plutovg_color_parse(&c, "notacolor", -1) == 0, "color_reject");

    /* transform parser */
    plutovg_matrix_t m;
    float x, y;
    check(plutovg_matrix_parse(&m, "translate(10,20) scale(2)", -1), "matrix_parse");
    plutovg_matrix_map(&m, 1, 1, &x, &y);
    check(near(x, 12) && near(y, 22), "matrix_map");
    plutovg_matrix_t inv;
    check(plutovg_matrix_invert(&m, &inv), "matrix_invert");
    plutovg_matrix_map(&inv, 12, 22, &x, &y);
    check(near(x, 1) && near(y, 1), "matrix_invert_map");
    check(!plutovg_matrix_parse(&m, "translate(10,", -1), "matrix_reject");

    /* path parser + geometry */
    plutovg_path_t* path = plutovg_path_create();
    check(plutovg_path_parse(path, "M10 10 H50 V30 H10 Z", -1), "path_parse");
    plutovg_rect_t e;
    plutovg_path_extents(path, &e, true);
    check(near(e.x, 10) && near(e.y, 10) && near(e.w, 40) && near(e.h, 20), "path_extents");
    check(near(plutovg_path_length(path), 120), "path_length");
    const plutovg_path_element_t* elems;
    check(plutovg_path_get_elements(path, &elems) > 0, "path_elements");
    plutovg_path_destroy(path);

    /* surface size limits */
    plutovg_surface_t* bad = plutovg_surface_create(0, 10);
    check(bad == NULL, "surface_reject_zero");
    bad = plutovg_surface_create(40000, 1);
    check(bad == NULL, "surface_reject_huge");

    /* rasterization */
    plutovg_surface_t* surface = plutovg_surface_create(32, 32);
    check(surface && plutovg_surface_get_width(surface) == 32 && plutovg_surface_get_stride(surface) == 128, "surface_create");
    plutovg_canvas_t* canvas = plutovg_canvas_create(surface);
    plutovg_canvas_set_rgb(canvas, 1, 0, 0);
    plutovg_canvas_fill_rect(canvas, 4, 4, 8, 8);
    check(pixel(surface, 6, 6) == 0xffff0000u, "fill_rect_inside");
    check(pixel(surface, 20, 20) == 0, "fill_rect_outside");
    plutovg_canvas_set_rgba(canvas, 0, 0, 1, 1);
    plutovg_canvas_circle(canvas, 24, 24, 6);
    plutovg_canvas_fill(canvas);
    check(pixel(surface, 24, 24) == 0xff0000ffu && pixel(surface, 31, 31) == 0, "fill_circle");
    plutovg_canvas_set_rgb(canvas, 0, 1, 0);
    plutovg_canvas_set_line_width(canvas, 2);
    plutovg_canvas_move_to(canvas, 0, 30);
    plutovg_canvas_line_to(canvas, 32, 30);
    plutovg_canvas_stroke(canvas);
    check(pixel(surface, 16, 30) == 0xff00ff00u, "stroke_line");
    check(plutovg_canvas_fill_contains(canvas, 1, 1) == false, "fill_contains_empty");

    /* PNG round-trip through the encoder and the decoder */
    sink_t sink = {NULL, 0};
    check(plutovg_surface_write_to_png_stream(surface, sink_write, &sink) && sink.len > 8, "png_write");
    plutovg_surface_t* back = plutovg_surface_load_from_image_data(sink.buf, (int)sink.len);
    check(back && plutovg_surface_get_width(back) == 32 && pixel(back, 6, 6) == 0xffff0000u && pixel(back, 24, 24) == 0xff0000ffu, "png_roundtrip");
    if(back)
        plutovg_surface_destroy(back);
    free(sink.buf);
    plutovg_canvas_destroy(canvas);
    plutovg_surface_destroy(surface);

    /* decode the repo's sample image */
    plutovg_surface_t* smiley = plutovg_surface_load_from_image_file(argv[1]);
    check(smiley != NULL, "load_smiley");
    if(smiley) {
        check(plutovg_surface_get_width(smiley) == 150 && plutovg_surface_get_height(smiley) == 150, "smiley_size");
        plutovg_surface_destroy(smiley);
    } else {
        check(0, "smiley_size");
    }

    /* base64 */
    static const char* b64 = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8DwHwAFBQIAX8jx0gAAAABJRU5ErkJggg==";
    plutovg_surface_t* one = plutovg_surface_load_from_image_base64(b64, -1);
    check(one && plutovg_surface_get_width(one) == 1 && plutovg_surface_get_height(one) == 1, "base64_png");
    if(one)
        plutovg_surface_destroy(one);

    /* text iterator */
    plutovg_text_iterator_t it;
    const char* utf8 = "a\xc3\xa9\xe2\x82\xac";
    plutovg_text_iterator_init(&it, utf8, -1, PLUTOVG_TEXT_ENCODING_UTF8);
    plutovg_codepoint_t cps[3] = {0, 0, 0};
    int n = 0;
    while(plutovg_text_iterator_has_next(&it) && n < 3)
        cps[n++] = plutovg_text_iterator_next(&it);
    check(n == 3 && cps[0] == 'a' && cps[1] == 0xe9 && cps[2] == 0x20ac, "text_iterator_utf8");

    return failures ? 1 : 0;
}
