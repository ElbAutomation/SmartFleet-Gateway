#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
/* Port von FM::Backup::Catalog, FM::Backup::Fetch::parse_list,
 * FM::Backup::Pack::fingerprint und FM::Miniserver::loxname fuer das Gateway
 * (Spec 2026-10-06-esp32-p2-backup). Die Fixture esp_backup_faelle.json aus
 * t_95 haelt beide Seiten gleich. */
#include "fm_bkcat.h"
#include "fm_gross.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sodium.h>

/* "praefix" exakt oder "praefix/..." */
static int baum(const char *p, const char *v)
{
    size_t n = strlen(v);
    return !strncmp(p, v, n) && (p[n] == 0 || p[n] == '/');
}

/* ^praefix[^/]*suffix$ */
static int muster(const char *p, const char *pre, const char *suf)
{
    size_t lp = strlen(p), a = strlen(pre), b = strlen(suf);
    if (lp < a + b || strncmp(p, pre, a) || strcmp(p + lp - b, suf)) return 0;
    for (size_t i = a; i < lp - b; i++) if (p[i] == '/') return 0;
    return 1;
}

int fm_bk_ausgeschlossen(const char *p)
{
    static const char *gleich[] = { "/sys/Secret.txt", "/sys/Sizes.bin", "/sys/UpdateInfo.xml", "/sys/addons.json",
        "/sys/links.txt", "/sys/monitor.json", "/sys/tokens.xml", "/sys/timezones.txt", "/sys/times.bin",
        "/sys/trusts/trusts.json", "/web/commonv2.agz", "/web/robots.txt", "/web/data/weatheru.bin" };
    if (!p || !*p) return 1;
    for (size_t i = 0; i < sizeof gleich / sizeof *gleich; i++) if (!strcmp(p, gleich[i])) return 1;
    if (muster(p, "/prog/Default", ".Loxone")) return 1;
    if (baum(p, "/sys/addons") || baum(p, "/sys/rem") || baum(p, "/sys/remoteconnect") || baum(p, "/sys/internal")
        || baum(p, "/web/stats")) return 1;
    if (muster(p, "/sys/ap_control", ".json") || muster(p, "/sys/ap_sections", ".json")) return 1;
    if (muster(p, "/sys/sys_", ".zip") || muster(p, "/sys/licenses", ".txt")) return 1;
    return 0;
}

int fm_bk_verzeichnisse(int stats, int logs, const char *out[6])
{
    /* sortiert wie scope_dirs: /log /prog /stats /sys /user /web */
    int n = 0;
    if (logs) out[n++] = "/log";
    out[n++] = "/prog";
    if (stats) out[n++] = "/stats";
    out[n++] = "/sys";
    out[n++] = "/user";
    out[n++] = "/web";
    return n;
}

void fm_bk_scope(int stats, int logs, char *out, size_t cap)
{
    snprintf(out, cap, "system%s%s", stats ? "+stats" : "", logs ? "+logs" : "");
}

static const char *leer(const char *p) { while (*p && isspace((unsigned char)*p)) p++; return p; }

/* ^(\S+)\s+(\d+)\s+\w{3}\s+\d+\s+[\d:]+\s+(.+)$, Name ohne . und .. */
int fm_bk_zeile(const char *s, fm_bk_zeile_t *z)
{
    memset(z, 0, sizeof *z);
    const char *p = leer(s), *t = p;
    while (*p && !isspace((unsigned char)*p)) p++;
    if (p == t) return 0;
    int verz = (p - t == 1 && *t == 'd');   /* $typ eq 'd' */
    if (!isspace((unsigned char)*p)) return 0;
    p = leer(p);
    if (!isdigit((unsigned char)*p)) return 0;
    long long g = 0;
    while (isdigit((unsigned char)*p)) g = g * 10 + (*p++ - '0');
    if (!isspace((unsigned char)*p)) return 0;
    p = leer(p);
    const char *d0 = p;
    for (int i = 0; i < 3; i++, p++) if (!isalnum((unsigned char)*p) && *p != '_') return 0;
    if (!isspace((unsigned char)*p)) return 0;
    p = leer(p);
    if (!isdigit((unsigned char)*p)) return 0;
    while (isdigit((unsigned char)*p)) p++;
    if (!isspace((unsigned char)*p)) return 0;
    p = leer(p);
    if (!isdigit((unsigned char)*p) && *p != ':') return 0;
    while (isdigit((unsigned char)*p) || *p == ':') p++;
    const char *d1 = p;
    if (!isspace((unsigned char)*p)) return 0;
    p = leer(p);
    size_t ln = strlen(p);
    while (ln && isspace((unsigned char)p[ln - 1])) ln--;
    if (!ln) return 0;
    if (ln >= sizeof z->name) return -1;   /* zu lang: melden, nicht still uebergehen */
    memcpy(z->name, p, ln);
    z->name[ln] = 0;
    if (!strcmp(z->name, ".") || !strcmp(z->name, "..")) return 0;
    /* Datum mit einfachen Leerzeichen: "Oct 6 15:13" */
    size_t o = 0;
    int sp = 0;
    for (const char *q = d0; q < d1 && o + 1 < sizeof z->datum; q++) {
        if (isspace((unsigned char)*q)) { if (!sp) z->datum[o++] = ' '; sp = 1; }
        else { z->datum[o++] = *q; sp = 0; }
    }
    z->datum[o] = 0;
    z->groesse = g;
    z->verz = verz;
    return 1;
}

/* Zeilen mit eingebetteten NUL-Bytes: Laenge mitfuehren, sortiert wie Perls sort (byteweise) */
typedef struct { char *p; size_t n; } zl_t;

static int zl_cmp(const void *a, const void *b)
{
    const zl_t *x = a, *y = b;
    size_t m = x->n < y->n ? x->n : y->n;
    int c = memcmp(x->p, y->p, m);
    return c ? c : (x->n < y->n ? -1 : x->n > y->n);
}

static void fp_aus(zl_t *z, size_t n, char hex[65])
{
    qsort(z, n, sizeof *z, zl_cmp);
    crypto_hash_sha256_state st;
    uint8_t h[32];
    crypto_hash_sha256_init(&st);
    for (size_t i = 0; i < n; i++) crypto_hash_sha256_update(&st, (const uint8_t *)z[i].p, z[i].n);
    crypto_hash_sha256_final(&st, h);
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", h[i]);
}

/* Zeile "a\0g\0c\n" in p (NULL: nur die Laenge) */
static size_t zeile3(char *p, const char *a, long long g, const char *c)
{
    char zahl[24];
    int lz = snprintf(zahl, sizeof zahl, "%lld", g);
    size_t la = strlen(a), lc = strlen(c), n = la + 1 + (size_t)lz + 1 + lc + 1;
    if (!p) return n;
    memcpy(p, a, la);
    p[la] = 0;
    memcpy(p + la + 1, zahl, (size_t)lz);
    p[la + 1 + lz] = 0;
    memcpy(p + la + 2 + lz, c, lc);
    p[n - 1] = '\n';
    return n;
}

/* Alle Zeilen in EINEM Block ueber fm_gross (auf dem Geraet PSRAM): je Datei
 * ein malloc legte 4510 kleine Zeilen in den knappen internen RAM, bis die
 * DMA-Puffer des W5500 scheiterten (Befund 2026-10-16, Heap-Hook im Backup).
 * feld(d, i, ...) liefert Pfad, Groesse und dritte Spalte des i-ten Eintrags;
 * extra (oder NULL) kommt als weitere Zeile dazu. */
typedef void (*fp_feld_fn)(const void *d, size_t i, const char **a, long long *g, const char **c);

static void fp_zeilen(const void *d, size_t n, fp_feld_fn feld, const zl_t *extra, char hex[65])
{
    const char *a, *c;
    long long g;
    size_t gesamt = 0;
    for (size_t i = 0; i < n; i++) { feld(d, i, &a, &g, &c); gesamt += zeile3(NULL, a, g, c); }
    zl_t *z = fm_gross_calloc((n + 1) * sizeof *z);
    char *puf = fm_gross_calloc(gesamt ? gesamt : 1);
    if (!z || !puf) { fm_gross_frei(z); fm_gross_frei(puf); hex[0] = 0; return; }
    char *p = puf;
    for (size_t i = 0; i < n; i++) {
        feld(d, i, &a, &g, &c);
        z[i].p = p;
        z[i].n = zeile3(p, a, g, c);
        p += z[i].n;
    }
    if (extra) z[n] = *extra;
    fp_aus(z, n + (extra ? 1 : 0), hex);
    fm_gross_frei(puf);
    fm_gross_frei(z);
}

static void feld_liste(const void *d, size_t i, const char **a, long long *g, const char **c)
{
    const fm_bk_liste_t *e = (const fm_bk_liste_t *)d + i;
    *a = e->pfad; *g = e->groesse; *c = e->datum;
}

static void feld_datei(const void *d, size_t i, const char **a, long long *g, const char **c)
{
    const fm_bk_datei_t *e = (const fm_bk_datei_t *)d + i;
    *a = e->pfad; *g = e->groesse; *c = e->sha;
}

void fm_bk_list_fp(const fm_bk_liste_t *d, size_t n, char hex[65])
{
    fp_zeilen(d, n, feld_liste, NULL, hex);
}

void fm_bk_inhalt_fp(const fm_bk_datei_t *d, size_t n, int verschl, char hex[65])
{
    char enc[11] = { 0, 'e', 'n', 'c', 'r', 'y', 'p', 't', 0, (char)(verschl ? '1' : '0'), '\n' };
    zl_t extra = { enc, sizeof enc };
    fp_zeilen(d, n, feld_datei, &extra, hex);
}

int fm_bk_url(const char *p, char *out, size_t cap)
{
    size_t o = 0;
    for (const unsigned char *q = (const unsigned char *)p; *q; q++) {
        if (isalnum(*q) || strchr("-._~/", *q)) {
            if (o + 1 >= cap) return -1;
            out[o++] = (char)*q;
        } else {
            if (o + 3 >= cap) return -1;
            o += (size_t)snprintf(out + o, cap - o, "%%%02X", *q);
        }
    }
    out[o] = 0;
    return 0;
}

int fm_bk_ll_wert(const char *j, char *out, size_t cap)
{
    const char *p = strstr(j ? j : "", "\"value\"");
    if (!p) return -1;
    p = strchr(p + 7, ':');
    if (!p) return -1;
    p++;
    while (*p == ' ') p++;
    size_t n = 0;
    if (*p == '"') { p++; while (p[n] && p[n] != '"') n++; }
    else { while (p[n] && strchr("0123456789.eE+-", p[n])) n++; }
    if (!n || n >= cap) return -1;
    memcpy(out, p, n);
    out[n] = 0;
    return 0;
}

int fm_bk_tzoffset(const char *w, int *sek)
{
    int h, m, s;
    char v;
    if (!w || sscanf(w, "%c%d:%d:%d", &v, &h, &m, &s) != 4 || (v != '+' && v != '-') || h < 0 || h > 14 || m < 0 || m > 59
        || s < 0 || s > 59) return -1;
    *sek = (v == '-' ? -1 : 1) * (h * 3600 + m * 60 + s);
    return 0;
}

int fm_bk_loxname(const char *ip, const char *ver, long long t, int off, char *out, size_t cap)
{
    unsigned a, b, c, d;
    char rest;
    if (!ip || !*ip || !ver || sscanf(ver, "%3u.%3u.%3u.%3u%c", &a, &b, &c, &d, &rest) != 4) return -1;
    time_t l = (time_t)(t + off);
    struct tm g;
    gmtime_r(&l, &g);
    snprintf(out, cap, "Backup_%s_%04d%02d%02d%02d%02d%02d_%02u%02u%02u%02u", ip, g.tm_year + 1900, g.tm_mon + 1, g.tm_mday,
             g.tm_hour, g.tm_min, g.tm_sec, a, b, c, d);
    return 0;
}

static void zeile_fertig(fm_bk_zerleger_t *z, fm_bk_zeile_fn fn, void *ctx)
{
    if (z->ueberlang) fn(ctx, "", 1);
    else {
        while (z->n && z->zeile[z->n - 1] == '\r') z->n--;
        z->zeile[z->n] = 0;
        if (z->n) fn(ctx, z->zeile, 0);
    }
    z->n = 0;
    z->ueberlang = 0;
}

void fm_bk_zerlegen(fm_bk_zerleger_t *z, const char *p, size_t n, fm_bk_zeile_fn fn, void *ctx)
{
    for (size_t i = 0; i < n; i++) {
        if (p[i] == '\n') { zeile_fertig(z, fn, ctx); continue; }
        if (z->n + 1 < sizeof z->zeile) z->zeile[z->n++] = p[i];
        else z->ueberlang = 1;
    }
}

void fm_bk_zerlegen_ende(fm_bk_zerleger_t *z, fm_bk_zeile_fn fn, void *ctx)
{
    if (z->n || z->ueberlang) zeile_fertig(z, fn, ctx);
}
