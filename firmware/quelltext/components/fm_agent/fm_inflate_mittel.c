#include "fm_inflate_mittel.h"
#include "miniz.h"
#include "esp_heap_caps.h"

typedef struct {
    tinfl_decompressor d;
    uint8_t fenster[TINFL_LZ_DICT_SIZE];
    size_t pos;
    int fertig;
} ti_t;

static void *ti_neu(void)
{
    ti_t *t = heap_caps_calloc(1, sizeof *t, MALLOC_CAP_SPIRAM);
    if (t) tinfl_init(&t->d);
    return t;
}

/* rohes Deflate (ZIP, ohne zlib-Kopf) mit umlaufendem Fenster */
static int ti_schreiben(void *v, const uint8_t *in, size_t n, fm_senke_fn aus, void *a)
{
    ti_t *t = v;
    while (!t->fertig) {
        size_t in_n = n, out_n = TINFL_LZ_DICT_SIZE - t->pos;
        tinfl_status s = tinfl_decompress(&t->d, in, &in_n, t->fenster, t->fenster + t->pos, &out_n,
                                          TINFL_FLAG_HAS_MORE_INPUT);
        in += in_n;
        n -= in_n;
        if (out_n && aus(a, t->fenster + t->pos, out_n)) return -1;
        t->pos = (t->pos + out_n) & (TINFL_LZ_DICT_SIZE - 1);
        if (s == TINFL_STATUS_DONE) { t->fertig = 1; break; }
        if (s < 0) return -1;
        if (s == TINFL_STATUS_NEEDS_MORE_INPUT && !n) break;
    }
    return 0;
}

static int ti_ende(void *v) { return ((ti_t *)v)->fertig ? 0 : -1; }
static void ti_frei(void *v) { heap_caps_free(v); }

const fm_inflate_t FM_INFLATE_ROM = { ti_neu, ti_schreiben, ti_ende, ti_frei };
