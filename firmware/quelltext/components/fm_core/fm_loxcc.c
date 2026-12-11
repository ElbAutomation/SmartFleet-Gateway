#include "fm_loxcc.h"
#include "fm_crc32.h"
#include "fm_gross.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAGIC 0xaabbcceeu
#define RING  65536u
#define STAU  4096

enum { LKOPF, LTOKEN, LLITLEN, LLIT, LOFS0, LOFS1, LMLEN, LFERTIG, LFEHLER };

struct fm_loxcc {
    fm_senke_fn senke;
    void *ctx;
    int z;
    uint8_t kopf[16];
    size_t kn;
    uint32_t csize, usize, crc_soll, crc;
    uint32_t gelesen;       /* verbrauchte Bytes nach dem Kopf */
    uint64_t erzeugt;       /* Bytes der Ausgabe */
    uint32_t lit, mlen;
    uint16_t ofs;
    uint8_t nib;
    uint8_t *ring;
    uint8_t stau[STAU];
    size_t sn;
    char fehler[96];
};

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static int fehler(fm_loxcc_t *x, const char *fmt, ...)
{
    if (!x->fehler[0]) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(x->fehler, sizeof x->fehler, fmt, ap);
        va_end(ap);
    }
    x->z = LFEHLER;
    return -1;
}

fm_loxcc_t *fm_loxcc_neu(fm_senke_fn senke, void *ctx)
{
    fm_loxcc_t *x = fm_gross_calloc(sizeof *x);
    if (!x) return NULL;
    x->ring = fm_gross_calloc(RING);
    if (!x->ring) { fm_gross_frei(x); return NULL; }
    x->senke = senke;
    x->ctx = ctx;
    return x;
}

void fm_loxcc_frei(fm_loxcc_t *x)
{
    if (!x) return;
    fm_gross_frei(x->ring);
    fm_gross_frei(x);
}

const char *fm_loxcc_fehler(const fm_loxcc_t *x) { return x->fehler; }

static int leeren(fm_loxcc_t *x)
{
    if (!x->sn) return 0;
    x->crc = fm_crc32(x->crc, x->stau, x->sn);
    size_t n = x->sn;
    x->sn = 0;
    if (x->senke && x->senke(x->ctx, x->stau, n)) return fehler(x, "Empfaenger hat abgebrochen");
    return 0;
}

static int raus(fm_loxcc_t *x, uint8_t b)
{
    if (x->erzeugt >= x->usize) return fehler(x, "Groesse falsch (mehr als %u Byte)", (unsigned)x->usize);
    x->ring[x->erzeugt & (RING - 1)] = b;
    x->erzeugt++;
    x->stau[x->sn++] = b;
    return x->sn == STAU ? leeren(x) : 0;
}

/* nach den Literalen: Ende der Daten (wie "last if $index >= $len") oder Rueckverweis */
static void nach_lits(fm_loxcc_t *x) { x->z = x->gelesen >= x->csize ? LFERTIG : LOFS0; }

static void nach_litkopf(fm_loxcc_t *x)
{
    if (x->lit) x->z = LLIT;
    else nach_lits(x);
}

static int kopieren(fm_loxcc_t *x)
{
    if (!x->ofs || x->ofs > x->erzeugt) return fehler(x, "Rueckverweis vor den Anfang der Daten");
    /* byteweise: der Bereich darf sich mit dem gerade entstehenden ueberlappen */
    for (uint32_t k = 0; k < x->mlen; k++)
        if (raus(x, x->ring[(x->erzeugt - x->ofs) & (RING - 1)])) return -1;
    x->z = x->gelesen >= x->csize ? LFERTIG : LTOKEN;
    return 0;
}

int fm_loxcc_schreiben(fm_loxcc_t *x, const uint8_t *p, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (x->z == LFEHLER) return -1;
        if (x->z == LKOPF) {
            x->kopf[x->kn++] = p[i];
            if (x->kn == 16) {
                if (le32(x->kopf) != MAGIC) return fehler(x, "falsches Format (Magic-Wort stimmt nicht)");
                x->csize = le32(x->kopf + 4);
                x->usize = le32(x->kopf + 8);
                x->crc_soll = le32(x->kopf + 12);
                x->z = x->csize ? LTOKEN : LFERTIG;
            }
            continue;
        }
        /* Bytes hinter der gepackten Groesse zaehlen nicht (substr im Plugin) */
        if (x->z == LFERTIG || x->gelesen >= x->csize) return 0;
        uint8_t b = p[i];
        x->gelesen++;
        switch (x->z) {
        case LTOKEN:
            x->lit = b >> 4;
            x->nib = b & 15;
            if (x->lit == 15) x->z = LLITLEN;
            else nach_litkopf(x);
            break;
        case LLITLEN:
            x->lit += b;
            if (x->lit > x->usize) return fehler(x, "Groesse falsch (Literalfolge laenger als die Datei)");
            if (b != 255) nach_litkopf(x);
            break;
        case LLIT:
            if (raus(x, b)) return -1;
            if (--x->lit == 0) nach_lits(x);
            break;
        case LOFS0:
            x->ofs = b;
            x->z = LOFS1;
            break;
        case LOFS1:
            x->ofs |= (uint16_t)(b << 8);
            x->mlen = 4u + x->nib;
            if (x->nib == 15) x->z = LMLEN;
            else if (kopieren(x)) return -1;
            break;
        case LMLEN:
            x->mlen += b;
            if (x->mlen > x->usize) return fehler(x, "Groesse falsch (Rueckverweis laenger als die Datei)");
            if (b != 255 && kopieren(x)) return -1;
            break;
        default:
            return -1;
        }
    }
    return x->z == LFEHLER ? -1 : 0;
}

int fm_loxcc_ende(fm_loxcc_t *x)
{
    if (x->z == LFEHLER) return -1;
    if (x->z == LKOPF) return fehler(x, "Datei zu kurz fuer einen LoxCC-Kopf");
    if (x->z != LFERTIG)
        return fehler(x, x->gelesen < x->csize ? "Datei abgeschnitten" : "Datenstrom endet mitten in einer Laengenangabe");
    if (leeren(x)) return -1;
    if (x->crc != x->crc_soll) return fehler(x, "Pruefsumme falsch (%u statt %u)", (unsigned)x->crc, (unsigned)x->crc_soll);
    if (x->erzeugt != x->usize)
        return fehler(x, "Groesse falsch (%llu statt %u Byte)", (unsigned long long)x->erzeugt, (unsigned)x->usize);
    return 0;
}
