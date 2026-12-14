/* Firmware-Update von GitHub (Open Source, Teil 4): Version aus der
 * Weiterleitung von releases/latest, Wahl der Version, Kopf des Images.
 * Ohne Signatur - Echtheit ueber TLS zu GitHub, Unversehrtheit ueber die
 * Pruefsumme im Image (esp_ota_end). Reine Funktionen, auf dem Host getestet. */
#ifndef FM_GWINDEX_H
#define FM_GWINDEX_H
#include <stddef.h>
#include <stdint.h>
#define FM_GW_MAX_GROESSE 6291456   /* OTA-Partition 6 MB (P4a, zxcvbn im Image) */
#define FM_GW_KOPF_LEN 80           /* Image-Kopf, Segmentkopf, esp_app_desc_t bis zur Version */
/* ".../releases/tag/vX.Y.Z" -> "X.Y.Z". 0 ok, -1 keine Version. */
int fm_gw_tag_version(const char *location, char *v, size_t cap);
/* Welche Version geholt wird. neueste: aus releases/latest ("" = unbekannt).
 * Zielversion nur per Auftrag; eine zurueckgerollte (gesperrt) nur per
 * Auftrag; nie aelter oder gleich der laufenden. 1 = out holen, 0 = nichts. */
int fm_gw_wahl(const char *laufend, const char *neueste, int auftrag, const char *ziel,
               const char *gesperrt, char *out, size_t cap);
/* Anfang eines Images: 0xE9, chip_id, esp_app_desc_t mit Version.
 * 0 ok (*v), 1 noch zu wenig Daten, -2 Form, -3 anderer Chip. */
int fm_gw_image_kopf(const uint8_t *d, size_t len, uint16_t chip_id, char *v, size_t cap);
int fm_fenster_enthaelt(int von, int bis, int minute_utc);
/* Tag (Unix-Tage, UTC) des Fensterbeginns: ein Fenster ueber Mitternacht
 * zaehlt als ein Tag. */
long long fm_fenster_tag(int von, int bis, long long unix_utc);
#endif
