#include "fm_stueck.h"
#include <string.h>

void fm_stueck_init(fm_stueck_t *s, uint8_t *puf, size_t stueck, int nr, fm_stueck_senden_fn fn, void *ctx)
{
    memset(s, 0, sizeof *s);
    s->puf = puf;
    s->stueck = stueck;
    s->nr = nr;
    s->senden = fn;
    s->ctx = ctx;
}

static int senden(fm_stueck_t *s)
{
    long long next = -1;
    int r = s->senden(s->ctx, s->nr, s->puf, s->plen, &next);
    s->plen = 0;
    if (r == 0) { s->nr++; return 0; }
    /* 409: der Server hat alles vor next; vorwaerts springen geht, zurueck nicht */
    if (r == 1 && next > s->nr) {
        s->ueber = (next - s->nr - 1) * (long long)s->stueck;
        s->nr = (int)next;
        return 0;
    }
    s->fehler = 1;
    return -1;
}

int fm_stueck_daten(void *v, const uint8_t *p, size_t n)
{
    fm_stueck_t *s = v;
    if (s->fehler) return -1;
    while (n) {
        if (s->ueber) {
            size_t k = (long long)n < s->ueber ? n : (size_t)s->ueber;
            s->ueber -= (long long)k;
            p += k;
            n -= k;
            continue;
        }
        size_t k = s->stueck - s->plen < n ? s->stueck - s->plen : n;
        memcpy(s->puf + s->plen, p, k);
        s->plen += k;
        p += k;
        n -= k;
        if (s->plen == s->stueck && senden(s)) return -1;
    }
    return 0;
}

int fm_stueck_ende(fm_stueck_t *s)
{
    if (s->fehler) return -1;
    /* der Server ist weiter, als die Datei lang ist: passt nicht zusammen */
    if (s->ueber) { s->fehler = 1; return -1; }
    return s->plen ? senden(s) : 0;
}
