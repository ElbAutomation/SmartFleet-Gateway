/* Ausgabe in Stuecke fester Groesse fuer die chunk-Uploads der Projektdatei
 * (Spec 2026-10-08-esp32-p3a-projektdatei, 3.3). Antwortet der Server mit 409
 * und next, geht es dort weiter - auch wenn er schon mehrere Stuecke weiter
 * ist; die Daten dazwischen werden verworfen. Zurueck geht es im Strom nicht. */
#ifndef FM_STUECK_H
#define FM_STUECK_H
#include "fm_senke.h"

/* 0 = angenommen; 1 = Server hat schon alles vor *next (409 mit next); -1 Fehler */
typedef int (*fm_stueck_senden_fn)(void *ctx, int nr, const uint8_t *p, size_t n, long long *next);

typedef struct {
    uint8_t *puf;
    size_t stueck, plen;
    int nr;
    long long ueber;        /* noch zu verwerfende Bytes nach einem Sprung */
    fm_stueck_senden_fn senden;
    void *ctx;
    int fehler;
} fm_stueck_t;

void fm_stueck_init(fm_stueck_t *s, uint8_t *puf, size_t stueck, int nr, fm_stueck_senden_fn fn, void *ctx);
int  fm_stueck_daten(void *s, const uint8_t *p, size_t n);   /* als fm_senke_fn; 0 ok, -1 Fehler */
int  fm_stueck_ende(fm_stueck_t *s);                         /* Reststueck senden */

#endif
