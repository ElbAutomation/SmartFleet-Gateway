#ifndef FM_GWINDEX_H
#define FM_GWINDEX_H
#include <stddef.h>
#include <stdint.h>
#define FM_GW_MAX_GROESSE 6291456   /* OTA-Partition 6 MB (P4a, zxcvbn im Image) */
typedef struct {
    char v[16], chip[12], datei[64];
    long long datum;
    size_t groesse;
    uint8_t sha256[32];
} fm_gw_eintrag_t;
/* chip: nur dessen Eintraege behalten (NULL = alle). Mehr gueltige Eintraege
 * als cap sind kein Fehler - behalten werden dann die neuesten. */
int fm_gwindex_parse(const char *text, size_t len, const uint8_t pub[32], const char *chip,
                     fm_gw_eintrag_t *out, size_t cap, size_t *n);
const fm_gw_eintrag_t *fm_gwindex_kandidat(const fm_gw_eintrag_t *e, size_t n, const char *chip,
                                           const char *laufend, const char *ziel, const char *gesperrt);
/* Auftrag: zurueckgerollte Version erlaubt, Zielversion beachtet; automatisch
 * weder noch (Spec 3.3.3). */
const fm_gw_eintrag_t *fm_gwindex_wahl(const fm_gw_eintrag_t *e, size_t n, const char *chip, const char *laufend,
                                       int auftrag, const char *ziel, const char *gesperrt);
int fm_fenster_enthaelt(int von, int bis, int minute_utc);
/* Tag (Unix-Tage, UTC) des Fensterbeginns: ein Fenster ueber Mitternacht
 * zaehlt als ein Tag. */
long long fm_fenster_tag(int von, int bis, long long unix_utc);
#endif
