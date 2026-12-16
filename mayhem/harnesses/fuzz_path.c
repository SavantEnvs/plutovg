/*
 * SVG path-data parser (plutovg_path_parse) plus everything that consumes a
 * path: extents, length, flatten, dash, then fill (both rules) and a dashed
 * stroke through the FreeType-derived rasterizer and stroker.
 */
#include <plutovg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if(size > 0x7fffffff)
        return -1;
    char* text = malloc(size ? size : 1);
    if(text == NULL)
        return 0;
    memcpy(text, data, size);
    plutovg_path_t* path = plutovg_path_create();
    if(plutovg_path_parse(path, text, (int)size)) {
        static const float dashes[] = {3.f, 1.5f, 0.5f, 2.f};
        plutovg_rect_t extents;
        plutovg_path_extents(path, &extents, true);
        plutovg_path_extents(path, &extents, false);
        float length = plutovg_path_length(path);
        /* Dashing emits one segment per dash period by design, so memory grows with
         * length / 7 (the dash period). Only dash paths whose dashed form stays
         * bounded (< ~1M segments); longer ones are still filled and stroked below. */
        bool dash = length == length && length < 7e6f;
        plutovg_path_destroy(plutovg_path_clone_flatten(path));
        if(dash)
            plutovg_path_destroy(plutovg_path_clone_dashed(path, 1.25f, dashes, 4));

        plutovg_surface_t* surface = plutovg_surface_create(128, 128);
        if(surface) {
            plutovg_canvas_t* canvas = plutovg_canvas_create(surface);
            plutovg_canvas_set_rgba(canvas, 0.2f, 0.4f, 0.8f, 0.7f);
            plutovg_canvas_set_fill_rule(canvas, PLUTOVG_FILL_RULE_NON_ZERO);
            plutovg_canvas_fill_path(canvas, path);
            plutovg_canvas_set_fill_rule(canvas, PLUTOVG_FILL_RULE_EVEN_ODD);
            plutovg_canvas_fill_path(canvas, path);
            plutovg_canvas_set_line_width(canvas, 3.f);
            plutovg_canvas_set_line_join(canvas, PLUTOVG_LINE_JOIN_ROUND);
            plutovg_canvas_set_line_cap(canvas, PLUTOVG_LINE_CAP_SQUARE);
            if(dash)
                plutovg_canvas_set_dash(canvas, 0.5f, dashes, 4);
            plutovg_canvas_stroke_path(canvas, path);
            plutovg_canvas_destroy(canvas);
            plutovg_surface_destroy(surface);
        }
    }
    plutovg_path_destroy(path);
    free(text);
    return 0;
}
