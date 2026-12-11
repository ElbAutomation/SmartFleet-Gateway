/* Empfaenger eines Datenstroms: 0 = weiter, sonst Abbruch. */
#ifndef FM_SENKE_H
#define FM_SENKE_H
#include <stddef.h>
#include <stdint.h>

typedef int (*fm_senke_fn)(void *ctx, const uint8_t *p, size_t n);

#endif
