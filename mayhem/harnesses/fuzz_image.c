/*
 * Image decode (bundled stb_image: png/jpg/bmp/gif/tga/psd/hdr/pnm/pic) via
 * plutovg_surface_load_from_image_data, then the decoded surface is used as a
 * plain or tiled texture with a fuzzed matrix and painted onto a canvas
 * (plutovg-blend.c transformed/tiled texture fetchers).
 * Input layout: 1 byte flags, 1 byte opacity, 6 x 2-byte matrix params, rest = image.
 */
#include <plutovg.h>
#include <stdlib.h>
#include "fuzz_common.h"

#define HEADER 14

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if(size < HEADER || size > 0x7fffffff)
        return -1;
    fuzz_reader_t r = {data, HEADER};
    uint8_t flags = fz_u8(&r);
    float opacity = fz_u8(&r) / 255.0f;
    float m[6];
    for(int i = 0; i < 6; i++) {
        int16_t v = (int16_t)fz_u16(&r);
        m[i] = (i < 4) ? v / 4096.0f : v / 64.0f;
    }

    plutovg_surface_t* image = plutovg_surface_load_from_image_data(data + HEADER, (int)(size - HEADER));
    if(image == NULL)
        return 0;
    plutovg_surface_t* surface = plutovg_surface_create(64, 64);
    if(surface) {
        plutovg_canvas_t* canvas = plutovg_canvas_create(surface);
        plutovg_matrix_t matrix;
        plutovg_matrix_init(&matrix, m[0], m[1], m[2], m[3], m[4], m[5]);
        plutovg_texture_type_t type = (flags & 1) ? PLUTOVG_TEXTURE_TYPE_TILED : PLUTOVG_TEXTURE_TYPE_PLAIN;
        plutovg_canvas_set_texture(canvas, image, type, opacity, (flags & 2) ? &matrix : NULL);
        if(flags & 4)
            plutovg_canvas_rotate(canvas, m[0]);
        if(flags & 8)
            plutovg_canvas_circle(canvas, 32, 32, 30);
        else
            plutovg_canvas_rect(canvas, 2, 2, 60, 60);
        plutovg_canvas_fill(canvas);
        plutovg_canvas_set_operator(canvas, (plutovg_operator_t)((flags >> 4) % 12));
        plutovg_canvas_paint(canvas);
        plutovg_canvas_destroy(canvas);
        plutovg_surface_destroy(surface);
    }
    plutovg_surface_destroy(image);
    return 0;
}
