#include "fm_chart.h"
#include "cJSON.h"
#include "fm_gross.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- UTF-8 und Zeichenklassen ------------------------------------------ */

/* ein Zeichen lesen; Laenge in *l, -1 bei ungueltigem UTF-8 */
static long zeichen(const unsigned char *p, int *l)
{
    if (p[0] < 0x80) { *l = 1; return p[0]; }
    int n = p[0] >= 0xF0 ? 4 : p[0] >= 0xE0 ? 3 : p[0] >= 0xC0 ? 2 : 0;
    if (!n || p[0] >= 0xF8) { *l = 1; return -1; }
    long cp = p[0] & (0x3F >> (n - 1));
    for (int i = 1; i < n; i++) {
        if ((p[i] & 0xC0) != 0x80) { *l = 1; return -1; }
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    *l = n;
    return cp;
}

static int leer_cp(long c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r' || c == 0x85 || c == 0xA0
        || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F
        || c == 0x3000;
}

/* \p{L}\p{M}\p{N}\p{S} oder _ - ASCII genau, darueber genaehert (Spec 5) */
static int namenszeichen(long c)
{
    if (c < 0) return 0;
    if (c < 0x80) return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'
                      || (c && strchr("$+<=>^`|~", (int)c));
    if (c < 0xA0 || leer_cp(c)) return 0;
    if (c == 0xA1 || c == 0xA7 || c == 0xAB || c == 0xB6 || c == 0xB7 || c == 0xBB || c == 0xBF) return 0;
    if ((c >= 0x2010 && c <= 0x2027) || (c >= 0x2030 && c <= 0x205E)) return 0;
    /* Formatzeichen (Cf) gehoeren zu keiner der Klassen L, M, N, S */
    if (c == 0xAD || c == 0x61C || c == 0x180E || (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E)
        || (c >= 0x2060 && c <= 0x2064) || c == 0xFEFF) return 0;
    return 1;
}

int fm_ch_name_ok(const char *s)
{
    int n = 0, l;
    for (const unsigned char *p = (const unsigned char *)s; *p; p += l) {
        if (!namenszeichen(zeichen(p, &l)) || ++n > 32) return 0;
    }
    return n >= 1;
}

static int ziffer(char c) { return c >= '0' && c <= '9'; }

/* Zahl nach -?\d+(\.\d+)?([eE][-+]?\d+)? ab p; Ende oder NULL */
static const char *zahl_ende(const char *p)
{
    if (*p == '-') p++;
    if (!ziffer(*p)) return NULL;
    while (ziffer(*p)) p++;
    if (*p == '.' && ziffer(p[1])) { p++; while (ziffer(*p)) p++; }
    if ((*p == 'e' || *p == 'E') && (ziffer(p[1]) || ((p[1] == '+' || p[1] == '-') && ziffer(p[2])))) {
        p += ziffer(p[1]) ? 1 : 2;
        while (ziffer(*p)) p++;
    }
    return p;
}

int fm_ch_ist_zahl(const char *s)
{
    const char *e = zahl_ende(s);
    return e && !*e;
}

static const char *ueber_leer(const char *p)
{
    int l;
    while (*p && leer_cp(zeichen((const unsigned char *)p, &l))) p += l;
    return p;
}

int fm_ch_zahl_mit_einheit(const char *s, double *z, char e[FM_CH_EINHEIT])
{
    const char *p = ueber_leer(s), *z0 = p, *z1 = zahl_ende(p);
    if (!z1) return 0;
    const char *u0 = ueber_leer(z1), *u1 = u0;
    int n = 0, l;
    /* Einheit bis zum letzten Nicht-Leerzeichen; keine Ziffer, hoechstens 12 Zeichen */
    for (const char *q = u0; *q; q += l) {
        long c = zeichen((const unsigned char *)q, &l);
        if (c < 0) return 0;
        if (ziffer((char)c) && c < 0x80) return 0;
        n++;
        if (!leer_cp(c)) { u1 = q + l; }
    }
    if (u1 > u0) {
        int k = 0;
        for (const char *q = u0; q < u1; q += l) { zeichen((const unsigned char *)q, &l); k++; }
        if (k > 12) return 0;
    }
    (void)n;
    char buf[64];
    size_t zl = (size_t)(z1 - z0);
    if (zl >= sizeof buf) return 0;
    memcpy(buf, z0, zl);
    buf[zl] = 0;
    *z = strtod(buf, NULL);
    size_t ul = (size_t)(u1 - u0);
    memcpy(e, u0, ul);
    e[ul] = 0;
    return 1;
}

/* ---- Antwort /all --------------------------------------------------------- */

typedef struct { const cJSON *o; long nr; int pos; } ausgang_t;

static int ausgang_cmp(const void *a, const void *b)
{
    const ausgang_t *x = a, *y = b;
    if (x->nr != y->nr) return x->nr < y->nr ? -1 : 1;
    return x->pos - y->pos;
}

/* wie Perls Hash: bei doppeltem Schluessel gewinnt der letzte */
static const cJSON *feld(const cJSON *o, const char *k)
{
    const cJSON *r = NULL, *c;
    if (!cJSON_IsObject(o)) return NULL;
    cJSON_ArrayForEach(c, o) if (c->string && !strcmp(c->string, k)) r = c;
    return r;
}

/* LL-Objekt mit Code 200 (Text oder Zahl), sonst NULL */
static const cJSON *ll_ok(const cJSON *d)
{
    const cJSON *ll = feld(d, "LL");
    if (!cJSON_IsObject(ll)) return NULL;
    const cJSON *c = feld(ll, "Code");
    if (cJSON_IsString(c) && !strcmp(c->valuestring, "200")) return ll;
    if (cJSON_IsNumber(c) && c->valuedouble == 200) return ll;
    return NULL;
}

/* Ausgaenge outputN aufsteigend nach N; Anzahl, *aus mit fm_gross_calloc */
static int ausgaenge(const cJSON *ll, ausgang_t **aus)
{
    int n = 0, pos = 0;
    const cJSON *k;
    cJSON_ArrayForEach(k, ll) n++;
    *aus = n ? fm_gross_calloc((size_t)n * sizeof **aus) : NULL;
    if (n && !*aus) return -1;
    n = 0;
    cJSON_ArrayForEach(k, ll) {
        pos++;
        const char *s = k->string;
        if (!s || strncmp(s, "output", 6) || !s[6]) continue;
        const char *q = s + 6;
        while (ziffer(*q)) q++;
        if (*q) continue;
        int spaeter = 0;   /* doppelter Schluessel: nur der letzte zaehlt */
        for (const cJSON *x = k->next; x && !spaeter; x = x->next) spaeter = x->string && !strcmp(x->string, s);
        if (spaeter) continue;
        (*aus)[n].o = k;
        (*aus)[n].nr = strtol(s + 6, NULL, 10);
        (*aus)[n].pos = pos;
        n++;
    }
    qsort(*aus, (size_t)n, sizeof **aus, ausgang_cmp);
    return n;
}

/* Name als Text, oder als JSON-Zahl so geschrieben, wie Perl sie liest ("5", "1e+20") */
static const char *name_von(const cJSON *o, char buf[32])
{
    const cJSON *n = feld(o, "name");
    const char *s = NULL;
    if (cJSON_IsString(n)) s = n->valuestring;
    else if (cJSON_IsNumber(n) && isfinite(n->valuedouble)) { snprintf(buf, 32, "%.15g", n->valuedouble); s = buf; }
    return cJSON_IsObject(o) && s && fm_ch_name_ok(s) ? s : NULL;
}

/* strenge Zahl: JSON-Zahl immer, Text nach ist_zahl; nie unendlich (Perl
 * schriebe "Inf" in den Spool, das ist kein JSON) */
static int streng(const cJSON *v, double *z)
{
    if (cJSON_IsNumber(v)) { *z = v->valuedouble; return isfinite(*z); }
    if (cJSON_IsString(v) && fm_ch_ist_zahl(v->valuestring)) { *z = strtod(v->valuestring, NULL); return isfinite(*z); }
    return 0;
}

static int wert_mit_einheit(const cJSON *v, double *z, char e[FM_CH_EINHEIT])
{
    if (cJSON_IsNumber(v)) { *z = v->valuedouble; e[0] = 0; return isfinite(*z); }
    return cJSON_IsString(v) && fm_ch_zahl_mit_einheit(v->valuestring, z, e) && isfinite(*z);
}

/* UTF-8 wie beim Dekodieren im Plugin: kaputte Folgen machen die Antwort unlesbar */
static int utf8_ok(const unsigned char *p, size_t n)
{
    for (size_t i = 0; i < n;) {
        unsigned char c = p[i];
        size_t k = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (!k || i + k > n) return 0;
        long cp = k == 1 ? c : c & (0x7F >> k);
        for (size_t j = 1; j < k; j++) {
            if ((p[i + j] & 0xC0) != 0x80) return 0;
            cp = (cp << 6) | (p[i + j] & 0x3F);
        }
        if ((k == 2 && cp < 0x80) || (k == 3 && cp < 0x800) || (k == 4 && cp < 0x10000) || cp > 0x10FFFF
            || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
        i += k;
    }
    return 1;
}

/* Rumpf parsen. \u0000 in Texten wird zu \u0001: cJSON schnitte den Text sonst
 * dort ab, ein Name "A\0B" gaelte als "A". Mit U+0001 faellt er wie bei Perl
 * durch die Namensregel, eine Zahl durch ist_zahl. */
static cJSON *parsen(const char *body, size_t len)
{
    if (!body || !utf8_ok((const unsigned char *)body, len)) return NULL;
    char *kopie = NULL;
    for (size_t i = 0; i + 5 < len; i++) {
        if (body[i] != '\\') continue;
        if (body[i + 1] == 'u' && !memcmp(body + i + 2, "0000", 4)) {
            if (!kopie) {
                kopie = fm_gross_calloc(len + 1);
                if (!kopie) return NULL;
                memcpy(kopie, body, len);
            }
            kopie[i + 5] = '1';
        }
        i++;   /* das maskierte Zeichen ueberspringen (auch \\) */
    }
    cJSON *d = cJSON_ParseWithLength(kopie ? kopie : body, len);
    fm_gross_frei(kopie);
    return d;
}

int fm_ch_parse_all(const char *body, size_t len, fm_ch_wert_t *aus, int max)
{
    cJSON *d = parsen(body, len);
    const cJSON *ll = ll_ok(d);
    if (!ll) { cJSON_Delete(d); return -1; }
    ausgang_t *a;
    int na = ausgaenge(ll, &a), n = 0;
    if (na < 0) { cJSON_Delete(d); return -1; }
    for (int i = 0; i < na && n < max; i++) {
        char nb[32];
        const char *nm = name_von(a[i].o, nb);
        double z;
        if (!nm || !streng(feld(a[i].o, "value"), &z)) continue;
        snprintf(aus[n].name, sizeof aus[n].name, "%s", nm);
        aus[n].v = z;
        aus[n].e[0] = 0;
        n++;
    }
    fm_gross_frei(a);
    if (!n && max > 0 && wert_mit_einheit(feld(ll, "value"), &aus[0].v, aus[0].e)) {
        snprintf(aus[0].name, sizeof aus[0].name, "value");
        n = 1;
    }
    cJSON_Delete(d);
    return n;
}

int fm_ch_klassifizieren(const char *body, size_t len, fm_ch_art_t aus[FM_CH_AUSGAENGE_MAX])
{
    cJSON *d = parsen(body, len);
    const cJSON *ll = ll_ok(d);
    if (!ll) { cJSON_Delete(d); return -1; }
    ausgang_t *a;
    int na = ausgaenge(ll, &a), n = 0;
    if (na < 0) { cJSON_Delete(d); return -1; }
    for (int i = 0; i < na; i++) {
        char nb[32];
        const char *nm = name_von(a[i].o, nb);
        if (!nm) continue;
        int doppelt = 0;
        for (int k = 0; k < n && !doppelt; k++) doppelt = !strcmp(aus[k].name, nm);
        if (doppelt) continue;
        if (n >= FM_CH_AUSGAENGE_MAX) break;
        double z;
        snprintf(aus[n].name, sizeof aus[n].name, "%s", nm);
        aus[n].zahl = streng(feld(a[i].o, "value"), &z);
        n++;
    }
    fm_gross_frei(a);
    const cJSON *v = feld(ll, "value");
    if (!n && (cJSON_IsString(v) || cJSON_IsNumber(v))) {
        double z;
        char e[FM_CH_EINHEIT];
        snprintf(aus[0].name, sizeof aus[0].name, "value");
        aus[0].zahl = wert_mit_einheit(v, &z, e);
        n = 1;
    }
    cJSON_Delete(d);
    return n;
}

int fm_ch_faellig(long long next, int gesetzt, long long now)
{
    if (!gesetzt || next > now + FM_CH_INTERVALL * 5) return 1;
    return next <= now;
}

/* Nach einem Erfolg der Anfang des naechsten 5-Minuten-Fachs des Servers
 * (bucket = ts - ts % 300), nicht now + 300 wie im Plugin: der Minutentakt
 * laeuft alle 60-70 s, mit now + 300 drifteten die Laeufe und liessen taeglich
 * Faecher leer (Abschlusspruefung P3b). Nach einem Fehlschlag in 60 s. */
long long fm_ch_naechster(long long now, int ok)
{
    return ok ? now - now % FM_CH_INTERVALL + FM_CH_INTERVALL : now + 60;
}

/* ---- Lesen ---------------------------------------------------------------- */

typedef struct { const fm_ch_ausw_t *a; size_t i; } idx_t;

static int idx_cmp(const void *x, const void *y)
{
    const idx_t *p = x, *q = y;
    int c = strcmp(p->a[p->i].b, q->a[q->i].b);
    return c ? c : (p->i < q->i ? -1 : p->i > q->i);
}

/* Indizes sortiert nach b, innerhalb gleicher b in Listenreihenfolge (wie keys/push im Plugin) */
static idx_t *nach_baustein(const fm_ch_ausw_t *a, size_t n)
{
    idx_t *x = fm_gross_calloc((n ? n : 1) * sizeof *x);
    if (!x) return NULL;
    for (size_t i = 0; i < n; i++) { x[i].a = a; x[i].i = i; }
    qsort(x, n, sizeof *x, idx_cmp);
    return x;
}

static int frist_um(const fm_ch_abruf_t *ab) { return ab->frist >= 0 && ab->jetzt(ab->ctx) > ab->frist; }

/* letzter Treffer gewinnt, wie das Hash im Plugin */
static const fm_ch_wert_t *suche(const fm_ch_wert_t *w, int n, const char *o)
{
    for (int k = n - 1; k >= 0; k--) if (!strcmp(w[k].name, o)) return &w[k];
    return NULL;
}

static int baustein_ok(const char *b)
{
    size_t l = strlen(b);
    if (l < 1 || l > 64) return 0;
    for (size_t i = 0; i < l; i++)
        if (!((b[i] >= '0' && b[i] <= '9') || (b[i] >= 'A' && b[i] <= 'Z') || (b[i] >= 'a' && b[i] <= 'z') || b[i] == '-')) return 0;
    return 1;
}

int fm_ch_werte_lesen(int msno, const fm_ch_ausw_t *a, size_t n, int start, const fm_ch_abruf_t *ab,
                      fm_ch_wert_fn aus, void *octx, fm_ch_lauf_t *erg)
{
    erg->fehlt = 0;
    erg->vollstaendig = 1;
    erg->naechster = 0;
    idx_t *x = nach_baustein(a, n);
    fm_ch_wert_t *w = fm_gross_calloc(FM_CH_PARSE_MAX * sizeof *w);
    size_t *blk = fm_gross_calloc((n ? n : 1) * sizeof *blk);   /* Beginn jedes Bausteins in x */
    if (!x || !w || !blk) { fm_gross_frei(x); fm_gross_frei(w); fm_gross_frei(blk); return -1; }
    size_t nb = 0;
    for (size_t i = 0; i < n; i++) if (!i || strcmp(a[x[i].i].b, a[x[i - 1].i].b)) blk[nb++] = i;
    int s = nb && start > 0 ? (int)((size_t)start % nb) : 0, consec = 0, gelaufen = 0;
    for (size_t k = 0; k < nb; k++) {
        size_t bi = ((size_t)s + k) % nb, von = blk[bi], bis = bi + 1 < nb ? blk[bi + 1] : n;
        const char *b = a[x[von].i].b;
        if (frist_um(ab)) { erg->vollstaendig = 0; break; }
        gelaufen++;
        size_t len = 0;
        const char *body = ab->hole(ab->ctx, msno, b, &len);
        int nw = body ? fm_ch_parse_all(body, len, w, FM_CH_PARSE_MAX) : -1;
        if (nw < 0) {
            erg->fehlt += (int)(bis - von);
            if (++consec >= FM_CH_AUSFALL_MAX) { erg->vollstaendig = 0; break; }
            continue;
        }
        consec = 0;
        for (size_t j = von; j < bis; j++) {
            const fm_ch_wert_t *t = suche(w, nw, a[x[j].i].o);
            if (t) aus(octx, b, a[x[j].i].o, t->v, t->e);
            else erg->fehlt++;
        }
    }
    erg->naechster = nb ? (int)(((size_t)s + (size_t)gelaufen) % nb) : 0;
    fm_gross_frei(x);
    fm_gross_frei(w);
    fm_gross_frei(blk);
    return 0;
}

int fm_ch_anforderungen_lesen(int msno, const fm_ch_ausw_t *a, size_t n, const fm_ch_abruf_t *ab,
                              fm_ch_antwort_fn antwort, void *actx, unsigned char *rest)
{
    idx_t *x = nach_baustein(a, n);
    fm_ch_wert_t *w = fm_gross_calloc(FM_CH_PARSE_MAX * sizeof *w);
    if (!x || !w) { fm_gross_frei(x); fm_gross_frei(w); return -1; }
    for (size_t von = 0; von < n;) {
        size_t bis = von + 1;
        while (bis < n && !strcmp(a[x[bis].i].b, a[x[von].i].b)) bis++;
        const char *b = a[x[von].i].b;
        if (!baustein_ok(b)) {
            for (size_t j = von; j < bis; j++) antwort(actx, x[j].i, 0, 0, NULL);
        } else if (frist_um(ab)) {
            for (size_t j = von; j < bis; j++) rest[x[j].i] = 1;
        } else {
            size_t len = 0;
            const char *body = ab->hole(ab->ctx, msno, b, &len);
            int nw = body ? fm_ch_parse_all(body, len, w, FM_CH_PARSE_MAX) : -1;
            for (size_t j = von; j < bis; j++) {
                const fm_ch_wert_t *t = nw > 0 ? suche(w, nw, a[x[j].i].o) : NULL;
                antwort(actx, x[j].i, t != NULL, t ? t->v : 0, t ? t->e : NULL);
            }
        }
        von = bis;
    }
    fm_gross_frei(x);
    fm_gross_frei(w);
    return 0;
}

/* /text/i im Typnamen */
static int text_typ(const char *t)
{
    for (; *t; t++) {
        const char *p = t, *q = "text";
        while (*q && *p && (*p | 0x20) == *q) { p++; q++; }
        if (!*q) return 1;
    }
    return 0;
}

int fm_el_abrufen(const fm_el_eintrag_t *l, size_t n, const fm_ch_abruf_t *ab,
                  void (*pause)(void *ctx, int ms), void *pctx, fm_el_ergebnis_fn erg, void *ectx)
{
    fm_ch_art_t *arten = fm_gross_calloc(FM_CH_AUSGAENGE_MAX * sizeof *arten);
    if (!arten) return -1;
    size_t i = 0;
    int abgerufen = 0;
    for (; i < n; i++) {
        if (i >= FM_EL_LAUF_MAX || frist_um(ab)) break;
        if (text_typ(l[i].typ)) {
            /* ok = 1 mit leeren Ausgaengen: der Server schliesst den Typ nach drei
             * Versuchen ab; /all wuerde bei Textbausteinen schreiben */
            erg(ectx, i, 1, arten, 0);
            continue;
        }
        if (abgerufen++ && pause) pause(pctx, FM_EL_PAUSE_MS);
        size_t len = 0;
        const char *body = ab->hole(ab->ctx, l[i].msno, l[i].b, &len);
        int na = body ? fm_ch_klassifizieren(body, len, arten) : -1;
        erg(ectx, i, na >= 0, arten, na >= 0 ? na : 0);
    }
    fm_gross_frei(arten);
    return (int)i;
}
