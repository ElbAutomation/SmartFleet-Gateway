/* Nicht gesicherte Dateien eines Backup-Laufs, siehe fm_bkfehl.h */
#include "fm_bkfehl.h"
#include "fm_meldung.h"
#include "fm_gross.h"
#include <stdio.h>
#include <string.h>

int fm_bkf_add(fm_bkf_liste_t *l, const char *pfad, int art, int status)
{
    if (!l || l->n >= FM_BKF_MAX) return 0;
    if (l->n == l->cap) {
        size_t cap = l->cap ? l->cap * 2 : 8;
        if (cap > FM_BKF_MAX) cap = FM_BKF_MAX;
        fm_bkf_t *f = fm_gross_calloc(cap * sizeof *f);
        if (!f) return -1;
        if (l->n) memcpy(f, l->f, l->n * sizeof *f);
        fm_gross_frei(l->f);
        l->f = f;
        l->cap = cap;
    }
    const char *p = pfad ? pfad : "";
    size_t len = strlen(p);
    char *k = fm_gross_calloc(len + 1);
    if (!k) return -1;
    memcpy(k, p, len);
    l->f[l->n++] = (fm_bkf_t){ k, art, status };
    return 0;
}

int fm_bkf_add_http(fm_bkf_liste_t *l, const char *pfad, int status)
{
    return fm_bkf_add(l, pfad, status ? FM_BKF_HTTP : FM_BKF_STILL, status);
}

void fm_bkf_frei(fm_bkf_liste_t *l)
{
    if (!l) return;
    for (size_t i = 0; i < l->n; i++) fm_gross_frei(l->f[i].pfad);
    fm_gross_frei(l->f);
    *l = (fm_bkf_liste_t){ 0 };
}

/* Zeichen (nicht Bytes) eines UTF-8-Textes */
static size_t zeichen(const char *s)
{
    size_t n = 0;
    for (; *s; s++) if (((unsigned char)*s & 0xC0) != 0x80) n++;
    return n;
}

/* Byte-Position nach den ersten k Zeichen */
static size_t nach_zeichen(const char *s, size_t k)
{
    size_t i = 0;
    while (s[i] && k) {
        i++;
        while (((unsigned char)s[i] & 0xC0) == 0x80) i++;
        k--;
    }
    return i;
}

void fm_bkf_kurz(const char *pfad, size_t max, char *out, size_t cap)
{
    if (!out || !cap) return;
    const char *p = pfad ? pfad : "";
    size_t z = zeichen(p);
    if (z <= max || max < 8) {
        snprintf(out, cap, "%s", p);
        return;
    }
    /* Anfang 45 %, Ende 55 %, dazwischen "…"; der Dateiname bleibt ganz,
     * solange vorn noch 5 Zeichen bleiben */
    size_t vorn = (max - 1) * 45 / 100, hinten = max - 1 - vorn;
    const char *sl = strrchr(p, '/');
    size_t name = sl ? zeichen(sl + 1) : 0;
    if (name > hinten) {
        hinten = name < max - 6 ? name : max - 6;
        vorn = max - 1 - hinten;
    }
    size_t bv = nach_zeichen(p, vorn), bh = nach_zeichen(p, z - hinten);
    snprintf(out, cap, "%.*s\xE2\x80\xA6%s", (int)bv, p, p + bh);
}

static cJSON *grund(const fm_bkf_t *f)
{
    switch (f->art) {
    case FM_BKF_HTTP:   return fm_m("grund_datei_http", 1, fm_mz(f->status));
    case FM_BKF_LANG:   return fm_m("grund_datei_pfad_zu_lang", 0);
    case FM_BKF_ARCHIV: return fm_m("grund_datei_archiv", 0);
    default:            return fm_m("grund_datei_keine_antwort", 0);
    }
}

static cJSON *kurz(const fm_bkf_t *f, size_t max)
{
    char k[256];
    fm_bkf_kurz(f->pfad, max, k, sizeof k);
    return fm_mt(k);
}

/* Flach statt verschachtelt (Liste in Liste): Server und fm_m_text erlauben
 * drei Ebenen, und "Miniserver <n>: ..." ist schon eine davon. */
static cJSON *bauen(const fm_bkf_liste_t *l, size_t fehlend, size_t gesamt, size_t max)
{
    cJSON *n = fm_mz((double)fehlend), *g = fm_mz((double)gesamt);
    if (l->n == 1 || fehlend <= 1) {
        if (fehlend <= 1) return fm_m("fw_nicht_gesichert_1", 4, n, g, kurz(&l->f[0], max), grund(&l->f[0]));
        return fm_m("fw_nicht_gesichert_1_mehr", 5, n, g, kurz(&l->f[0], max), grund(&l->f[0]),
                    fm_mz((double)(fehlend - 1)));
    }
    if (fehlend == 2)
        return fm_m("fw_nicht_gesichert_2", 6, n, g, kurz(&l->f[0], max), grund(&l->f[0]),
                    kurz(&l->f[1], max), grund(&l->f[1]));
    return fm_m("fw_nicht_gesichert_2_mehr", 7, n, g, kurz(&l->f[0], max), grund(&l->f[0]),
                kurz(&l->f[1], max), grund(&l->f[1]), fm_mz((double)(fehlend - 2)));
}

cJSON *fm_bkf_meldung(const fm_bkf_liste_t *l, size_t fehlend, size_t gesamt)
{
    if (!l || !l->n || !fehlend)
        return fm_m("fw_nicht_gesichert", 2, fm_mz((double)fehlend), fm_mz((double)gesamt));
    /* 48 Zeichen je Pfad wie im Entwurf; reicht der Platz nicht (zwei lange
     * Pfade mit langem Grund), kuerzer - der Text ist Schluessel der Meldung */
    static const size_t STUFEN[] = { 48, 36, 24, 20 };
    cJSON *m = NULL;
    char t[600];
    for (size_t s = 0; s < sizeof STUFEN / sizeof *STUFEN; s++) {
        cJSON_Delete(m);
        m = bauen(l, fehlend, gesamt, STUFEN[s]);
        fm_m_text(m, t, sizeof t);
        if (zeichen(t) <= FM_BKF_TEXT_MAX) break;
    }
    return m;
}

size_t fm_bkf_detail(const fm_bkf_liste_t *l, size_t fehlend, char *out, size_t cap)
{
    if (!out || !cap) return 0;
    out[0] = 0;
    if (!l) return 0;
    size_t n = 0, gezeigt = 0;
    char z[600];
    for (size_t i = 0; i < l->n; i++) {
        cJSON *g = grund(&l->f[i]);
        char gt[80];
        fm_m_text(g, gt, sizeof gt);
        cJSON_Delete(g);
        int w = snprintf(z, sizeof z, "%s%s (%s)", n ? "\n" : "", l->f[i].pfad, gt);
        if (w < 0 || (size_t)w >= sizeof z || n + (size_t)w + 24 >= cap) break;
        memcpy(out + n, z, (size_t)w + 1);
        n += (size_t)w;
        gezeigt++;
    }
    if (fehlend > gezeigt) {
        int w = snprintf(out + n, cap - n, "%sund %u weitere", n ? "\n" : "", (unsigned)(fehlend - gezeigt));
        if (w > 0 && (size_t)w < cap - n) n += (size_t)w;
    }
    return n;
}
