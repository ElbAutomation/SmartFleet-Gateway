#ifndef FM_7Z_MITTEL_H
#define FM_7Z_MITTEL_H
#include "fm_7z.h"

void fm_7z_mittel_geraet(fm_7z_mittel_t *m);   /* ROM-Deflate, mbedTLS, Hardware-RNG */
void fm_7z_mittel_frei(void);                  /* Deflate-Zustand (PSRAM) freigeben */

#endif
