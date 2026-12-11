/* LoxCC im Strom: Port von FM::Loxplan::unpack_loxcc (Spec
 * 2026-10-08-esp32-p3a-projektdatei, 3.5). Ein Rueckverweis reicht hoechstens
 * 65535 Byte zurueck, deshalb haelt der Entpacker nur die letzten 64 KB der
 * Ausgabe. CRC32 und Groesse laufen mit und werden am Ende gegen den Kopf
 * geprueft. */
#ifndef FM_LOXCC_H
#define FM_LOXCC_H
#include "fm_senke.h"

typedef struct fm_loxcc fm_loxcc_t;

fm_loxcc_t *fm_loxcc_neu(fm_senke_fn senke, void *ctx);              /* NULL = kein Speicher */
int  fm_loxcc_schreiben(fm_loxcc_t *x, const uint8_t *p, size_t n);  /* 0 ok, -1 Fehler */
int  fm_loxcc_ende(fm_loxcc_t *x);                                   /* 0 = vollstaendig, CRC und Groesse stimmen */
const char *fm_loxcc_fehler(const fm_loxcc_t *x);
void fm_loxcc_frei(fm_loxcc_t *x);

#endif
