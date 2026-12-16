/*
 * SVG transform-list parser (plutovg_matrix_parse) and CSS color parser
 * (plutovg_color_parse: named colors, #hex, rgb()/rgba()/hsl()/hsla()).
 * The first byte selects the parser; the rest is passed on an exact-size heap
 * copy so any over-read lands in ASan's redzone.
 */
#include <plutovg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if(size < 1 || size > 0x7fffffff)
        return -1;
    uint8_t sel = data[0];
    size--;
    char* text = malloc(size ? size : 1);
    if(text == NULL)
        return 0;
    memcpy(text, data + 1, size);
    if(sel & 1) {
        plutovg_matrix_t m, inv;
        if(plutovg_matrix_parse(&m, text, (int)size)) {
            plutovg_rect_t rc = {0, 0, 10, 10}, out;
            if(plutovg_matrix_invert(&m, &inv))
                plutovg_matrix_map_rect(&inv, &rc, &out);
            plutovg_matrix_map_rect(&m, &rc, &out);
        }
    } else {
        plutovg_color_t c;
        if(plutovg_color_parse(&c, text, (int)size) > 0) {
            (void)plutovg_color_to_rgba32(&c);
            (void)plutovg_color_to_argb32(&c);
        }
    }
    free(text);
    return 0;
}
