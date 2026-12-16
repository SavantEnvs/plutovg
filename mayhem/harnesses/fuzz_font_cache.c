/*
 * plutovg_font_face_cache_load_file: maps a font file, enumerates TTC faces
 * and walks each face's `name` table (UTF-16 / Mac Roman family names) and
 * `head` style flags, then lazily loads faces via plutovg_font_face_cache_get.
 * The input is written to a private temp file (under $TMPDIR) per run, and the
 * cache is created and destroyed per input, so no state crosses iterations.
 */
#include <plutovg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char* families[] = {"DejaVu Sans", "Fuzz", "", "Arial", "Times New Roman"};

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    const char* tmp = getenv("TMPDIR");
    if(tmp == NULL || *tmp == 0)
        tmp = "/tmp";
    char name[4096];
    snprintf(name, sizeof(name), "%s/plutovg-fontcache-XXXXXX", tmp);
    int fd = mkstemp(name);
    if(fd < 0)
        return 0;
    size_t off = 0;
    while(off < size) {
        ssize_t w = write(fd, data + off, size - off);
        if(w <= 0)
            break;
        off += (size_t)w;
    }
    close(fd);

    plutovg_font_face_cache_t* cache = plutovg_font_face_cache_create();
    if(plutovg_font_face_cache_load_file(cache, name) > 0) {
        for(size_t i = 0; i < sizeof(families) / sizeof(families[0]); i++) {
            for(int style = 0; style < 4; style++) {
                plutovg_font_face_t* face = plutovg_font_face_cache_get(cache, families[i], style & 1, style & 2);
                if(face) {
                    float a, d, lg;
                    plutovg_rect_t e;
                    plutovg_font_face_get_metrics(face, 12.f, &a, &d, &lg, &e);
                    (void)plutovg_font_face_text_extents(face, 12.f, "Hg", 2, PLUTOVG_TEXT_ENCODING_UTF8, &e);
                }
            }
        }
    }
    plutovg_font_face_cache_destroy(cache);
    unlink(name);
    return 0;
}
