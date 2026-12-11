/* Kopplung mit dem Server - Ablauf wie agent/bin/fm_enroll.pl (Spec P1a, 5):
 * Code lesen -> Schluessel erzeugen -> hello: Kette gegen die eingebauten
 * Wurzeln UND den Fingerprint pruefen -> selbstsignierte Anforderung ->
 * ausgestellte Kette pruefen -> erst dann im NVS ablegen. Ein untergeschobener
 * Server scheitert, bevor der Token gesendet wurde. Nur synchron (wie das Plugin). */
#ifndef FM_KOPPLUNG_H
#define FM_KOPPLUNG_H
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

typedef struct {
    char site[100];
    char server[256];
    char pfad[128];       /* Pfadpraefix der Basis-URL, geht in jede Signatur ein */
    int  lb;              /* 1 = Server auf einem LoxBerry: TLS ohne Pruefung */
    uint8_t sk[64], pub[32], srvpub[32];
    char partner[96];
} fm_kopplung_t;

int fm_gekoppelt(void);
int fm_kopplung_laden(fm_kopplung_t *k);          /* 0 = gekoppelt */
/* name: Standortname-Vorschlag (Geraetename). ergebnis: {site, name, partner}.
 * fehler: code_ungueltig, uhrzeit, hello, kette, fingerprint, enroll, status,
 * zertifikat, fremder_schluessel, nvs. 0 ok. */
int fm_enroll(const char *code, const char *name, cJSON *ergebnis, char *fehler, size_t cap);

#endif
