/* Konfiguration und Geheimnisse im NVS (Namensraum "fm"). Geschrieben wird
 * nur bei einer Aenderung ueber die Seite oder bei der Kopplung - nie im
 * Betrieb (Dach-Konzept Abschnitt 4). Laufzustand bleibt im RAM. */
#ifndef FM_NVS_H
#define FM_NVS_H
#include <stddef.h>
#include <stdint.h>

#include "fm_netz.h"   /* fm_netcfg_t */

int  fm_nvs_init(void);
int  fm_nvs_get_str(const char *key, char *out, size_t cap);           /* 0 ok, -1 fehlt */
int  fm_nvs_set_str(const char *key, const char *val);
int  fm_nvs_get_blob(const char *key, void *out, size_t cap, size_t *len);   /* 0 ok, -1 fehlt, -2 nicht lesbar */
int  fm_nvs_set_blob(const char *key, const void *val, size_t len);
int  fm_nvs_get_u8(const char *key, uint8_t *out);
int  fm_nvs_set_u8(const char *key, uint8_t val);
int  fm_nvs_erase_key(const char *key);
int  fm_nvs_netz_lesen(fm_netcfg_t *c);                                 /* 0 ok, -1 keins */
int  fm_nvs_netz_schreiben(const fm_netcfg_t *c);
/* Probezeit: alte Konfiguration nach netz_alt, n_probe = 1, neue nach netz */
int  fm_nvs_netz_probe(const fm_netcfg_t *neu);
int  fm_nvs_netz_zurueck(void);                                         /* netz_alt -> netz, Probe aus */
void fm_nvs_netz_probe_ende(void);                                      /* netz_alt und n_probe loeschen */
void fm_nvs_alles_loeschen(void);                                       /* Werksreset */

#endif
