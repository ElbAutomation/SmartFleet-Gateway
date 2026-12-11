/* Firmware-Update des Gateways (Spec 2026-10-06-geraete-updates, 3.3/3.4):
 * signierte Versionsliste von der Downloadquelle, Image in die freie
 * OTA-Partition mit SHA-256-Pruefung, Rueckfall ueber den Bootloader, wenn die
 * neue Firmware nicht bis zum ersten erfolgreichen Sync kommt. */
#ifndef FM_UPDATE_H
#define FM_UPDATE_H
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

void fm_update_start(void);                                   /* Task starten, Rueckfall erkennen */
int  fm_update_auftrag(const char *ziel, char *r, size_t cap);  /* Auftrag firmware_update; ziel optional */
int  fm_update_ausstehend(void);                               /* 1 = neue Firmware noch nicht bestaetigt (Neustart rollt zurueck) */
void fm_update_sync_ok(void);                                 /* nach jedem erfolgreichen Sync */
void fm_update_status(cJSON *o);                              /* {letzte, ergebnis, ts, verfuegbar, laeuft, geladen, gesamt, ausstehend, sucht, geprueft, pruef_fehler} */

/* Update durch den Admin (Spec 2026-10-11-esp32-p4b-fernwartung, 16). NULL =
 * frei, sonst der Fehlercode fuer die Seite (update_ausstehend, update_laeuft). */
const char *fm_update_sperre(void);
/* Nur nachsehen, ob es eine neuere Version gibt (Button neben "Verfuegbar");
 * Ergebnis im Status (verfuegbar, geprueft, pruef_fehler). 1 = angenommen. */
int  fm_update_suchen(void);
/* Paket vom Server abholen (Fernwartung, 16.3): id = 32 Hexzeichen. 1 = angenommen. */
int  fm_update_paket_holen(const char *id);

/* Paket .sfw vor Ort (POST /api/firmware, 16.3): Daten stueckweise. Der Kopf
 * wird geprueft, bevor geschrieben wird; Entwicklungs-Builds nehmen auch ein
 * rohes Image (0xE9). *grund = Fehlercode (paket_signatur, paket_form,
 * paket_chip, groesse, hash, flash, image, ...). */
typedef struct fm_update_paket fm_update_paket_t;
fm_update_paket_t *fm_update_paket_neu(void);                 /* NULL, wenn gesperrt oder kein Speicher */
int  fm_update_paket_daten(fm_update_paket_t *p, const uint8_t *d, size_t n, const char **grund);   /* 0 weiter */
int  fm_update_paket_ende(fm_update_paket_t *p, const char **grund);   /* 0 = aktiviert, Neustart folgt */
void fm_update_paket_frei(fm_update_paket_t *p);

#endif
