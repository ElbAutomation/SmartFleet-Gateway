/* RAM-Ringlog (Spec 2026-10-11-esp32-p4b-fernwartung, 7) */
#include "fm_ringlog.h"
#include <string.h>

void fm_ringlog_init(fm_ringlog_t *r, char *buf, size_t cap)
{
    memset(r, 0, sizeof *r);
    r->buf = buf;
    r->cap = cap;
}

void fm_ringlog_schreiben(fm_ringlog_t *r, const char *s, size_t n)
{
    if (!r->buf || !r->cap) return;
    if (n > r->cap) {               /* nur das Ende passt hinein */
        s += n - r->cap;
        n = r->cap;
        r->ueberlauf = 1;
    }
    if (r->n + n > r->cap) r->ueberlauf = 1;
    size_t erst = r->cap - r->pos < n ? r->cap - r->pos : n;
    memcpy(r->buf + r->pos, s, erst);
    memcpy(r->buf, s + erst, n - erst);
    r->pos = (r->pos + n) % r->cap;
    r->n = r->n + n > r->cap ? r->cap : r->n + n;
}

/* i-tes Byte des gespeicherten Inhalts (0 = aeltestes) */
static char an(const fm_ringlog_t *r, size_t i)
{
    size_t start = (r->pos + r->cap - r->n) % r->cap;
    return r->buf[(start + i) % r->cap];
}

size_t fm_ringlog_ende(const fm_ringlog_t *r, size_t max, char *out, size_t cap)
{
    if (!cap) return 0;
    size_t lim = r->n;
    if (lim > max) lim = max;
    if (lim > cap - 1) lim = cap - 1;
    size_t ab = r->n - lim;        /* Beginn des Ausschnitts im Inhalt */
    /* Zeilenanfang bekannt: Beginn des Logs oder ein LF davor */
    int anfang = (ab == 0 && !r->ueberlauf) || (ab > 0 && an(r, ab - 1) == '\n');
    if (!anfang) {
        for (size_t i = 0; i + 1 < lim; i++) {
            if (an(r, ab + i) == '\n') { ab += i + 1; lim -= i + 1; break; }
        }
    }
    for (size_t i = 0; i < lim; i++) out[i] = an(r, ab + i);
    out[lim] = 0;
    return lim;
}
