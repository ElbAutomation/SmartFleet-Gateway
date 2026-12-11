/* ZIP im Strom (Spec 2026-10-08-esp32-p3a-projektdatei, 3.5): sucht den ersten
 * Eintrag sps0.Loxone oder sps0.LoxCC und reicht dessen gepackte Bytes weiter;
 * alles davor wird uebersprungen, danach liest der Leser nicht weiter. Nur
 * Methode 0 und 8, Groessen im lokalen Kopf (kein Bit 3). Entpackt wird
 * draussen (fm_projektstrom). */
#ifndef FM_ZIPSTROM_H
#define FM_ZIPSTROM_H
#include "fm_senke.h"

enum { FM_ZS_LOXONE = 1, FM_ZS_LOXCC = 2 };

typedef struct {
    int (*beginn)(void *ctx, int art, int methode);   /* Ziel-Eintrag gefunden; 0 = weiter */
    fm_senke_fn daten;                                 /* gepackte Bytes des Ziel-Eintrags */
    void *ctx;
    int z;
    uint8_t kopf[30];
    size_t kn;
    uint16_t flags, methode, name_n, extra_n, ni;
    char name[16];
    int ziel, gefunden;
    uint32_t csize, rest;
    uint32_t crc, usize;                               /* aus dem lokalen Kopf des Eintrags */
    char fehler[96];                                   /* leer, wenn ein Rueckruf abbrach */
} fm_zs_t;

void fm_zs_init(fm_zs_t *z, int (*beginn)(void *ctx, int art, int methode), fm_senke_fn daten, void *ctx);
int  fm_zs_schreiben(fm_zs_t *z, const uint8_t *p, size_t n);   /* 0 ok, -1 Fehler */
int  fm_zs_ende(fm_zs_t *z);                                    /* 0 = Ziel-Eintrag vollstaendig gelesen */

#endif
