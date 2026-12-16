/* Small byte-stream reader shared by the plutovg harnesses. */
#ifndef PLUTOVG_FUZZ_COMMON_H
#define PLUTOVG_FUZZ_COMMON_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    const uint8_t* data;
    size_t size;
} fuzz_reader_t;

static inline uint8_t fz_u8(fuzz_reader_t* r)
{
    if(r->size == 0)
        return 0;
    uint8_t v = r->data[0];
    r->data++;
    r->size--;
    return v;
}

static inline uint16_t fz_u16(fuzz_reader_t* r)
{
    uint16_t v = fz_u8(r);
    return (uint16_t)(v | (fz_u8(r) << 8));
}

static inline int32_t fz_i32(fuzz_reader_t* r)
{
    uint32_t v = 0;
    for(int i = 0; i < 4; i++)
        v |= (uint32_t)fz_u8(r) << (8 * i);
    return (int32_t)v;
}

/* A float in a bounded range most of the time, a raw bit pattern (inf, nan,
 * huge) otherwise, so the rasterizer also sees extreme coordinates. */
static inline float fz_float(fuzz_reader_t* r, float lo, float hi)
{
    uint8_t mode = fz_u8(r);
    if(mode < 0xF0) {
        uint16_t v = fz_u16(r);
        return lo + (hi - lo) * ((float)v / 65535.0f);
    }
    uint32_t bits = (uint32_t)fz_i32(r);
    float f;
    memcpy(&f, &bits, sizeof(f));
    return f;
}

#endif
