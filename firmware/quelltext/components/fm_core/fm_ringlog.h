/* RAM-Ringlog fuer die Methode log.tail der Fernwartung (Spec
 * 2026-10-11-esp32-p4b-fernwartung, 7). Ohne Sperre - der Aufrufer sperrt. */
#ifndef FM_RINGLOG_H
#define FM_RINGLOG_H
#include <stddef.h>

typedef struct { char *buf; size_t cap, pos, n; int ueberlauf; } fm_ringlog_t;

void   fm_ringlog_init(fm_ringlog_t *r, char *buf, size_t cap);
void   fm_ringlog_schreiben(fm_ringlog_t *r, const char *s, size_t n);
/* Letzte hoechstens max Byte (und hoechstens cap-1), beginnend an einem
 * Zeilenanfang, sofern im Ausschnitt einer liegt; NUL-terminiert, Laenge. */
size_t fm_ringlog_ende(const fm_ringlog_t *r, size_t max, char *out, size_t cap);

#endif
