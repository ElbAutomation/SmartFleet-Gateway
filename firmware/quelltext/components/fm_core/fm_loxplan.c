#include "fm_loxplan.h"
#include <string.h>

#define LOXONE_EPOCH 1230768000LL   /* 2009-01-01 UTC, wie FM::Loxplan */

static char klein(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static int beginnt(const char *s, const char *pre)
{
    for (; *pre; s++, pre++) if (klein(*s) != *pre) return 0;
    return 1;
}

static int endet(const char *s, const char *suf)
{
    size_t l = strlen(s), k = strlen(suf);
    return l >= k && beginnt(s + l - k, suf);
}

/* wie lc($a) cmp lc($b) auf Bytes */
static int vergleich(const char *a, const char *b)
{
    for (;; a++, b++) {
        unsigned char x = (unsigned char)klein(*a), y = (unsigned char)klein(*b);
        if (x != y || !x) return (int)x - (int)y;
    }
}

int fm_lp_kandidat(const char *name, int verz)
{
    return !verz && beginnt(name, "sps_") && !beginnt(name, "sps_old") && (endet(name, ".zip") || endet(name, ".loxcc"));
}

int fm_lp_waehle(const fm_bk_zeile_t *e, size_t n)
{
    int best = -1;
    for (size_t i = 0; i < n; i++)
        if (fm_lp_kandidat(e[i].name, e[i].verz) && (best < 0 || vergleich(e[i].name, e[best].name) > 0)) best = (int)i;
    return best;
}

static int leer(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
static int wort(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }

/* Wert mit den fuenf XML-Entitaeten aufloesen (ein Durchgang ist gleichwertig zu
 * den fuenf Ersetzungen des Plugins mit &amp; zuletzt: keine Ersetzung erzeugt
 * ein neues '&'). Gekuerzt an einer UTF-8-Grenze. */
static void wert(const char *p, size_t n, char *out, size_t cap)
{
    static const struct { const char *e; char c; } ENT[] = {
        { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' }, { "&amp;", '&' } };
    size_t w = 0;
    int gekuerzt = 0;
    for (size_t r = 0; r < n;) {
        if (w + 1 >= cap) { gekuerzt = 1; break; }
        char c = p[r];
        size_t l = 1;
        if (c == '&') {
            for (size_t k = 0; k < sizeof ENT / sizeof *ENT; k++) {
                size_t el = strlen(ENT[k].e);
                if (n - r >= el && !memcmp(p + r, ENT[k].e, el)) { c = ENT[k].c; l = el; break; }
            }
        }
        out[w++] = c;
        r += l;
    }
    if (gekuerzt) {
        while (w && ((unsigned char)out[w - 1] & 0xC0) == 0x80) w--;
        if (w && (unsigned char)out[w - 1] >= 0xC0) w--;
    }
    out[w] = 0;
}

void fm_lp_metadaten(const char *k, size_t n, fm_lp_meta_t *m)
{
    static const char T[] = "Type=\"Document\"";
    const size_t tl = sizeof T - 1;
    memset(m, 0, sizeof *m);
    size_t a = 0, e = 0;
    int gefunden = 0;
    /* <C\s+Type="Document"([^>]*)> - der erste Treffer */
    for (size_t i = 0; !gefunden && i + 2 < n; i++) {
        if (k[i] != '<' || k[i + 1] != 'C' || !leer(k[i + 2])) continue;
        size_t j = i + 2;
        while (j < n && leer(k[j])) j++;
        if (n - j < tl || memcmp(k + j, T, tl)) continue;
        a = e = j + tl;
        while (e < n && k[e] != '>') e++;
        if (e < n) gefunden = 1;
    }
    if (!gefunden) return;
    char dates[32] = "";
    /* (\w+)="([^"]*)" der Reihe nach; ein spaeteres Attribut gleichen Namens gewinnt */
    for (size_t p = a; p < e;) {
        if (!wort(k[p])) { p++; continue; }
        size_t r = p;
        while (r < e && wort(k[r])) r++;
        if (r + 1 >= e || k[r] != '=' || k[r + 1] != '"') { p++; continue; }
        size_t v = r + 2, q = v;
        while (q < e && k[q] != '"') q++;
        if (q >= e) { p++; continue; }
        size_t nl = r - p;
        if (nl == 13 && !memcmp(k + p, "ConfigVersion", 13)) wert(k + v, q - v, m->config_version, sizeof m->config_version);
        else if (nl == 7 && !memcmp(k + p, "Creator", 7)) wert(k + v, q - v, m->creator, sizeof m->creator);
        else if (nl == 4 && !memcmp(k + p, "Cust", 4)) wert(k + v, q - v, m->cust, sizeof m->cust);
        else if (nl == 5 && !memcmp(k + p, "DateS", 5)) wert(k + v, q - v, dates, sizeof dates);
        p = q + 1;
    }
    /* ConfigVersion mit genau acht Ziffern: Punktnotation ohne fuehrende Nullen */
    const char *cv = m->config_version;
    int acht = strlen(cv) == 8;
    for (int i = 0; acht && i < 8; i++) if (cv[i] < '0' || cv[i] > '9') acht = 0;
    if (acht) {
        char t[16];
        size_t o = 0;
        for (int i = 0; i < 8; i += 2) {
            int z = (cv[i] - '0') * 10 + (cv[i + 1] - '0');
            if (i) t[o++] = '.';
            if (z >= 10) t[o++] = (char)('0' + z / 10);
            t[o++] = (char)('0' + z % 10);
        }
        t[o] = 0;
        memcpy(m->config_version, t, o + 1);
    }
    /* DateS nur aus Ziffern: Loxone-Epoche + DateS */
    size_t dl = strlen(dates);
    int ziffern = dl > 0 && dl <= 18;
    for (size_t i = 0; ziffern && i < dl; i++) if (dates[i] < '0' || dates[i] > '9') ziffern = 0;
    if (ziffern) {
        long long v = 0;
        for (size_t i = 0; i < dl; i++) v = v * 10 + (dates[i] - '0');
        m->config_ts = LOXONE_EPOCH + v;
    }
}
