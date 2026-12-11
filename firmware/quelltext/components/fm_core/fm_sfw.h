/* Firmwarepaket .sfw (Spec 2026-10-11-esp32-p4b-fernwartung, 16.2):
 * "SFGW1\n", Umschlag wie index.txt mit genau einem Eintrag, "\n", Image.
 * Erzeugt von tools/pki/fm-release gateway-paket. */
#ifndef FM_SFW_H
#define FM_SFW_H
#include <stddef.h>
#include <stdint.h>
#include "fm_gwindex.h"

#define FM_SFW_KOPF_MAX 4096

/* d/len: Anfang des Pakets. 0 = gueltig (*e, *kopf = Byte bis zum Image),
 * 1 = noch zu wenig Daten fuer den Kopf, -1 Signatur, -2 Form (Kennung,
 * Zeilen, nicht genau ein Eintrag), -3 Paket fuer einen anderen Chip. */
int fm_sfw_kopf(const uint8_t *d, size_t len, const uint8_t pub[32], const char *chip,
                fm_gw_eintrag_t *e, size_t *kopf);
#endif
