#include "fm_projektstrom.h"
#include "fm_crc32.h"
#include "fm_gross.h"
#include "fm_loxcc.h"
#include "fm_zipstrom.h"
#include <sodium.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct fm_ps {
    int ist_zip, art, methode;
    const fm_inflate_t *inf;
    void *iz;                 /* Deflate-Zustand, nur bei Methode 8 */
    fm_zs_t zs;
    fm_loxcc_t *lx;           /* nur bei LoxCC */
    fm_senke_fn senke;
    void *sctx;
    long long verwerfen, groesse;
    int senke_fehler, fehler;
    uint32_t eintrag_crc;     /* ZIP: Inhalt des Eintrags gegen CRC und Groesse im Kopf */
    long long eintrag_n;
    void (*fort)(void *ctx);
    void *fort_ctx;
    crypto_hash_sha256_state sha;
    char kopf[FM_PS_KOPF];
    size_t kn;
    char grund[128];
};

static int setze(fm_ps_t *x, const char *g)
{
    if (!x->grund[0]) snprintf(x->grund, sizeof x->grund, "%s", g);
    x->fehler = 1;
    return -1;
}

/* letzte Stufe: Hash, Kopf, Senke ab Byte verwerfen */
static int ausgabe(void *ctx, const uint8_t *p, size_t n)
{
    fm_ps_t *x = ctx;
    crypto_hash_sha256_update(&x->sha, p, n);
    if (x->kn < FM_PS_KOPF) {
        size_t k = FM_PS_KOPF - x->kn < n ? FM_PS_KOPF - x->kn : n;
        memcpy(x->kopf + x->kn, p, k);
        x->kn += k;
    }
    long long vor = x->groesse;
    x->groesse += (long long)n;
    if (x->fort) for (long long t = vor / FM_PS_TAKT; t < x->groesse / FM_PS_TAKT; t++) x->fort(x->fort_ctx);
    if (!x->senke || x->groesse <= x->verwerfen) return 0;
    size_t ab = vor >= x->verwerfen ? 0 : (size_t)(x->verwerfen - vor);
    if (x->senke(x->sctx, p + ab, n - ab)) { x->senke_fehler = 1; return -1; }
    return 0;
}

static int nach_inflate(void *ctx, const uint8_t *p, size_t n)
{
    fm_ps_t *x = ctx;
    if (x->ist_zip) {
        /* wie 7z x im Plugin: der Eintrag muss zu CRC32 und Groesse im Kopf
         * passen; mehr als angegeben wird sofort abgelehnt (Abschlusspruefung P3a) */
        x->eintrag_n += (long long)n;
        if (x->eintrag_n > (long long)x->zs.usize) return setze(x, "Groesse des ZIP-Eintrags falsch (mehr als im Kopf angegeben)");
        x->eintrag_crc = fm_crc32(x->eintrag_crc, p, n);
    }
    return x->art == FM_ZS_LOXCC ? fm_loxcc_schreiben(x->lx, p, n) : ausgabe(x, p, n);
}

static int roh(void *ctx, const uint8_t *p, size_t n)
{
    fm_ps_t *x = ctx;
    if (x->methode != 8) return nach_inflate(x, p, n);
    if (x->inf->schreiben(x->iz, p, n, nach_inflate, x) == 0) return 0;
    /* der Entpacker meldet nur -1: Grund unten in der Kette, sonst die Daten selbst */
    if (!x->senke_fehler && !(x->lx && fm_loxcc_fehler(x->lx)[0])) setze(x, "Deflate-Daten fehlerhaft");
    return -1;
}

static int beginn(void *ctx, int art, int methode)
{
    fm_ps_t *x = ctx;
    x->art = art;
    x->methode = methode;
    if (methode == 8) {
        if (!x->inf) return setze(x, "kein Entpacker fuer Deflate");
        if (!(x->iz = x->inf->neu())) return setze(x, "zu wenig Speicher zum Entpacken (Deflate)");
    }
    if (art == FM_ZS_LOXCC && !(x->lx = fm_loxcc_neu(ausgabe, x))) return setze(x, "zu wenig Speicher zum Entpacken (LoxCC)");
    return 0;
}

int fm_ps_art(const char *name)
{
    size_t l = strlen(name);
    char e[8] = "";
    const char *p = strrchr(name, '.');
    if (!p || p == name || (size_t)(name + l - p) >= sizeof e) return -1;
    for (size_t i = 0; p[i]; i++) e[i] = (char)(p[i] >= 'A' && p[i] <= 'Z' ? p[i] + 32 : p[i]);
    return !strcmp(e, ".zip") ? 1 : !strcmp(e, ".loxcc") ? 0 : -1;
}

fm_ps_t *fm_ps_neu(int ist_zip, const fm_inflate_t *inf, fm_senke_fn senke, void *sctx, long long verwerfen)
{
    fm_ps_t *x = fm_gross_calloc(sizeof *x);
    if (!x) return NULL;
    x->ist_zip = ist_zip;
    x->inf = inf;
    x->senke = senke;
    x->sctx = sctx;
    x->verwerfen = verwerfen;
    crypto_hash_sha256_init(&x->sha);
    if (ist_zip) {
        fm_zs_init(&x->zs, beginn, roh, x);
    } else if (beginn(x, FM_ZS_LOXCC, 0)) {
        fm_gross_frei(x);
        return NULL;
    }
    return x;
}

static void grund_finden(fm_ps_t *x)
{
    if (x->grund[0]) return;
    const char *g = x->senke_fehler ? "Empfaenger hat abgebrochen"
                  : (x->lx && fm_loxcc_fehler(x->lx)[0]) ? fm_loxcc_fehler(x->lx)
                  : x->zs.fehler[0] ? x->zs.fehler : "Datenstrom fehlerhaft";
    setze(x, g);
}

void fm_ps_fortschritt(fm_ps_t *x, void (*fn)(void *ctx), void *ctx)
{
    x->fort = fn;
    x->fort_ctx = ctx;
}

int fm_ps_schreiben(fm_ps_t *x, const uint8_t *d, size_t n)
{
    if (x->fehler) return -1;
    int rc = x->ist_zip ? fm_zs_schreiben(&x->zs, d, n) : fm_loxcc_schreiben(x->lx, d, n);
    if (rc) { grund_finden(x); return -1; }
    return 0;
}

int fm_ps_ende(fm_ps_t *x, char sha[65], long long *groesse)
{
    if (x->fehler) return -1;
    if (x->ist_zip && fm_zs_ende(&x->zs)) { grund_finden(x); return -1; }
    if (x->iz && x->inf->ende(x->iz)) return setze(x, "Deflate-Strom unvollstaendig");
    if (x->ist_zip && x->eintrag_n != (long long)x->zs.usize) return setze(x, "Groesse des ZIP-Eintrags falsch");
    if (x->ist_zip && x->eintrag_crc != x->zs.crc) return setze(x, "Pruefsumme des ZIP-Eintrags falsch");
    if (x->lx && fm_loxcc_ende(x->lx)) { grund_finden(x); return -1; }
    uint8_t h[32];
    crypto_hash_sha256_final(&x->sha, h);
    for (int i = 0; i < 32; i++) sprintf(sha + 2 * i, "%02x", h[i]);
    *groesse = x->groesse;
    return 0;
}

const char *fm_ps_fehler(const fm_ps_t *x) { return x->grund; }

const char *fm_ps_kopf(const fm_ps_t *x, size_t *n)
{
    *n = x->kn;
    return x->kopf;
}

void fm_ps_frei(fm_ps_t *x)
{
    if (!x) return;
    if (x->iz) x->inf->frei(x->iz);
    fm_loxcc_frei(x->lx);
    fm_gross_frei(x);
}
