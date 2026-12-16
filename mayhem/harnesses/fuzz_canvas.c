/*
 * plutovg-fuzz: drives the plutovg_canvas_* drawing API with an opcode stream.
 * Successor of the legacy mayhemheroes harness (written for the removed pre-1.0
 * plutovg_t API). Reaches surface allocation (plutovg_surface_create with raw
 * fuzzed dimensions), path building, the stroker, the FreeType-derived
 * rasterizer, gradients, textures (plain/tiled with matrices) and every
 * compositing operator in plutovg-blend.c.
 */
#include <plutovg.h>
#include <stdlib.h>
#include "fuzz_common.h"

/* Cap the drawn surface: plutovg_surface_create accepts up to 32767x32767
 * (4 GiB), which only measures the allocator. Out-of-range values still go to
 * plutovg_surface_create so its own dimension checks are exercised. */
#define MAX_PIXELS (512 * 512)

static plutovg_surface_t* make_surface(fuzz_reader_t* r)
{
    int w = fz_i32(r);
    int h = fz_i32(r);
    if(w <= 0 || h <= 0 || w >= 32768 || h >= 32768) {
        /* Out of the documented range: must be rejected with NULL. */
        plutovg_surface_t* s = plutovg_surface_create(w, h);
        if(s)
            plutovg_surface_destroy(s);
        w = 1 + (int)((unsigned)w % 512);
        h = 1 + (int)((unsigned)h % 512);
    } else if((long long)w * h > MAX_PIXELS) {
        w = 1 + w % 512;
        h = 1 + h % 512;
    }
    return plutovg_surface_create(w, h);
}

static void read_matrix(fuzz_reader_t* r, plutovg_matrix_t* m, float scale, float shift)
{
    float a = fz_float(r, -scale, scale), b = fz_float(r, -scale, scale);
    float c = fz_float(r, -scale, scale), d = fz_float(r, -scale, scale);
    float e = fz_float(r, -shift, shift), f = fz_float(r, -shift, shift);
    plutovg_matrix_init(m, a, b, c, d, e, f);
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    fuzz_reader_t r = {data, size};
    plutovg_surface_t* surface = make_surface(&r);
    if(surface == NULL)
        return 0;
    plutovg_canvas_t* canvas = plutovg_canvas_create(surface);

    /* A small texture source with a fixed pattern. */
    int tw = 1 + fz_u8(&r) % 64, th = 1 + fz_u8(&r) % 64;
    plutovg_surface_t* texture = plutovg_surface_create(tw, th);
    if(texture) {
        unsigned char* p = plutovg_surface_get_data(texture);
        int stride = plutovg_surface_get_stride(texture);
        for(int y = 0; y < th; y++)
            for(int x = 0; x < tw * 4; x++)
                p[y * stride + x] = (unsigned char)(x * 7 + y * 13);
    }

    int ops = 0;
    while(r.size > 0 && ops++ < 256) {
        uint8_t op = fz_u8(&r) % 40;
        switch(op) {
        case 0: {
            float x = fz_float(&r, -100, 600), y = fz_float(&r, -100, 600);
            plutovg_canvas_move_to(canvas, x, y);
            break;
        }
        case 1: {
            float x = fz_float(&r, -100, 600), y = fz_float(&r, -100, 600);
            plutovg_canvas_line_to(canvas, x, y);
            break;
        }
        case 2: {
            float v[4];
            for(int i = 0; i < 4; i++)
                v[i] = fz_float(&r, -100, 600);
            plutovg_canvas_quad_to(canvas, v[0], v[1], v[2], v[3]);
            break;
        }
        case 3: {
            float v[6];
            for(int i = 0; i < 6; i++)
                v[i] = fz_float(&r, -1000, 1000);
            plutovg_canvas_cubic_to(canvas, v[0], v[1], v[2], v[3], v[4], v[5]);
            break;
        }
        case 4: {
            float rx = fz_float(&r, -10, 400), ry = fz_float(&r, -10, 400), ang = fz_float(&r, -7, 7);
            uint8_t f = fz_u8(&r);
            float x = fz_float(&r, -100, 600), y = fz_float(&r, -100, 600);
            plutovg_canvas_arc_to(canvas, rx, ry, ang, f & 1, f & 2, x, y);
            break;
        }
        case 5: {
            float v[4];
            for(int i = 0; i < 4; i++)
                v[i] = fz_float(&r, -100, 600);
            plutovg_canvas_rect(canvas, v[0], v[1], v[2], v[3]);
            break;
        }
        case 6: {
            float v[6];
            for(int i = 0; i < 6; i++)
                v[i] = fz_float(&r, -100, 600);
            plutovg_canvas_round_rect(canvas, v[0], v[1], v[2], v[3], v[4], v[5]);
            break;
        }
        case 7: {
            float cx = fz_float(&r, -100, 600), cy = fz_float(&r, -100, 600);
            float rx = fz_float(&r, -10, 400), ry = fz_float(&r, -10, 400);
            plutovg_canvas_ellipse(canvas, cx, cy, rx, ry);
            break;
        }
        case 8: {
            float cx = fz_float(&r, -100, 600), cy = fz_float(&r, -100, 600), rr = fz_float(&r, -10, 400);
            float a0 = fz_float(&r, -20, 20), a1 = fz_float(&r, -20, 20);
            plutovg_canvas_arc(canvas, cx, cy, rr, a0, a1, fz_u8(&r) & 1);
            break;
        }
        case 9: plutovg_canvas_close_path(canvas); break;
        case 10: plutovg_canvas_new_path(canvas); break;
        case 11: {
            float v[4];
            for(int i = 0; i < 4; i++)
                v[i] = fz_float(&r, 0, 1);
            plutovg_canvas_set_rgba(canvas, v[0], v[1], v[2], v[3]);
            break;
        }
        case 12:
        case 13: {
            plutovg_gradient_stop_t stops[8];
            int n = fz_u8(&r) % 9;
            for(int i = 0; i < n; i++) {
                stops[i].offset = fz_float(&r, -0.5f, 1.5f);
                plutovg_color_init_rgba32(&stops[i].color, (unsigned int)fz_i32(&r));
            }
            plutovg_spread_method_t spread = (plutovg_spread_method_t)(fz_u8(&r) % 3);
            plutovg_matrix_t m;
            read_matrix(&r, &m, 4, 300);
            const plutovg_matrix_t* mp = (fz_u8(&r) & 1) ? &m : NULL;
            float v[6];
            for(int i = 0; i < 6; i++)
                v[i] = fz_float(&r, -100, 600);
            if(op == 12)
                plutovg_canvas_set_linear_gradient(canvas, v[0], v[1], v[2], v[3], spread, stops, n, mp);
            else
                plutovg_canvas_set_radial_gradient(canvas, v[0], v[1], v[2], v[3], v[4], v[5], spread, stops, n, mp);
            break;
        }
        case 14: {
            plutovg_texture_type_t type = (plutovg_texture_type_t)(fz_u8(&r) & 1);
            float opacity = fz_float(&r, 0, 1);
            plutovg_matrix_t m;
            read_matrix(&r, &m, 8, 600);
            const plutovg_matrix_t* mp = (fz_u8(&r) & 1) ? &m : NULL;
            if(texture)
                plutovg_canvas_set_texture(canvas, texture, type, opacity, mp);
            break;
        }
        case 15: {
            plutovg_matrix_t m;
            read_matrix(&r, &m, 8, 600);
            plutovg_canvas_transform(canvas, &m);
            break;
        }
        case 16: {
            float x = fz_float(&r, -300, 300), y = fz_float(&r, -300, 300);
            plutovg_canvas_translate(canvas, x, y);
            break;
        }
        case 17: {
            float x = fz_float(&r, -8, 8), y = fz_float(&r, -8, 8);
            plutovg_canvas_scale(canvas, x, y);
            break;
        }
        case 18: plutovg_canvas_rotate(canvas, fz_float(&r, -7, 7)); break;
        case 19: {
            float x = fz_float(&r, -4, 4), y = fz_float(&r, -4, 4);
            plutovg_canvas_shear(canvas, x, y);
            break;
        }
        case 20: plutovg_canvas_reset_matrix(canvas); break;
        case 21: plutovg_canvas_set_line_width(canvas, fz_float(&r, -2, 60)); break;
        case 22: plutovg_canvas_set_line_cap(canvas, (plutovg_line_cap_t)(fz_u8(&r) % 3)); break;
        case 23: plutovg_canvas_set_line_join(canvas, (plutovg_line_join_t)(fz_u8(&r) % 3)); break;
        case 24: plutovg_canvas_set_miter_limit(canvas, fz_float(&r, -1, 20)); break;
        case 25: {
            float dashes[8];
            int n = fz_u8(&r) % 9;
            for(int i = 0; i < n; i++)
                dashes[i] = fz_float(&r, -5, 50);
            plutovg_canvas_set_dash(canvas, fz_float(&r, -50, 50), dashes, n);
            break;
        }
        case 26: plutovg_canvas_set_operator(canvas, (plutovg_operator_t)(fz_u8(&r) % 12)); break;
        case 27: plutovg_canvas_set_opacity(canvas, fz_float(&r, -0.5f, 1.5f)); break;
        case 28: plutovg_canvas_set_fill_rule(canvas, (plutovg_fill_rule_t)(fz_u8(&r) & 1)); break;
        case 29: plutovg_canvas_save(canvas); break;
        case 30: plutovg_canvas_restore(canvas); break;
        case 31: plutovg_canvas_clip_preserve(canvas); break;
        case 32: plutovg_canvas_fill_preserve(canvas); break;
        case 33: plutovg_canvas_stroke_preserve(canvas); break;
        case 34: plutovg_canvas_paint(canvas); break;
        case 35: {
            float v[4];
            for(int i = 0; i < 4; i++)
                v[i] = fz_float(&r, -100, 600);
            plutovg_canvas_clip_rect(canvas, v[0], v[1], v[2], v[3]);
            break;
        }
        case 36: {
            float x = fz_float(&r, -100, 600), y = fz_float(&r, -100, 600);
            (void)plutovg_canvas_fill_contains(canvas, x, y);
            (void)plutovg_canvas_stroke_contains(canvas, x, y);
            (void)plutovg_canvas_clip_contains(canvas, x, y);
            break;
        }
        case 37: {
            plutovg_rect_t e;
            plutovg_canvas_fill_extents(canvas, &e);
            plutovg_canvas_stroke_extents(canvas, &e);
            plutovg_canvas_clip_extents(canvas, &e);
            break;
        }
        case 38: plutovg_canvas_fill(canvas); break;
        case 39: plutovg_canvas_stroke(canvas); break;
        }
    }
    plutovg_canvas_fill(canvas);

    plutovg_canvas_destroy(canvas);
    if(texture)
        plutovg_surface_destroy(texture);
    plutovg_surface_destroy(surface);
    return 0;
}
