/*
 * plutovg_surface_load_from_image_base64: plutovg's own base64 decoder
 * (plutovg-surface.c) followed by the stb_image decoders. The input is copied
 * to an exact-size buffer so over-reads hit ASan's redzone; it is passed both
 * with an explicit length and (on a NUL-terminated copy) with length -1.
 */
#include <plutovg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if(size > 0x7ffffffe)
        return -1;
    char* buf = malloc(size ? size : 1);
    if(buf == NULL)
        return 0;
    memcpy(buf, data, size);
    plutovg_surface_t* s = plutovg_surface_load_from_image_base64(buf, (int)size);
    if(s)
        plutovg_surface_destroy(s);
    free(buf);

    if(memchr(data, 0, size) == NULL) {
        char* z = malloc(size + 1);
        if(z == NULL)
            return 0;
        memcpy(z, data, size);
        z[size] = 0;
        s = plutovg_surface_load_from_image_base64(z, -1);
        if(s)
            plutovg_surface_destroy(s);
        free(z);
    }
    return 0;
}
