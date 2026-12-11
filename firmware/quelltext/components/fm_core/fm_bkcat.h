/* Backup-Katalog des Gateways: Port von FM::Backup::Catalog, parse_list,
 * FM::Backup::Pack::fingerprint und FM::Miniserver::loxname (Spec
 * 2026-10-06-esp32-p2-backup). Fixture: tests/fixtures/esp_backup_faelle.json. */
#ifndef FM_BKCAT_H
#define FM_BKCAT_H
#include <stddef.h>

typedef struct { char name[192]; long long groesse; int verz; char datum[20]; } fm_bk_zeile_t;
typedef struct { const char *pfad; long long groesse; const char *datum; } fm_bk_liste_t;
typedef struct { const char *pfad; long long groesse; char sha[65]; } fm_bk_datei_t;

/* fslist zeilenweise aus dem Strom, ohne die ganze Antwort zu puffern (eine
 * Miniserver-Statistik kann beliebig viele Eintraege haben). Zeilen ueber
 * 1023 Byte kommen einmal mit ueberlang = 1. */
typedef struct { char zeile[1024]; size_t n; int ueberlang; } fm_bk_zerleger_t;
typedef void (*fm_bk_zeile_fn)(void *ctx, const char *zeile, int ueberlang);
void fm_bk_zerlegen(fm_bk_zerleger_t *z, const char *p, size_t n, fm_bk_zeile_fn fn, void *ctx);
void fm_bk_zerlegen_ende(fm_bk_zerleger_t *z, fm_bk_zeile_fn fn, void *ctx);

int  fm_bk_zeile(const char *zeile, fm_bk_zeile_t *z);           /* 1 Eintrag, 0 uebergehen, -1 Name zu lang */
int  fm_bk_ausgeschlossen(const char *pfad);
int  fm_bk_verzeichnisse(int stats, int logs, const char *out[6]); /* Anzahl, sortiert */
void fm_bk_scope(int stats, int logs, char *out, size_t cap);    /* system[+stats][+logs] */
/* SHA-256 ueber die sortierten Zeilen pfad\0groesse\0datum\n */
void fm_bk_list_fp(const fm_bk_liste_t *d, size_t n, char hex[65]);
/* wie FM::Backup::Pack::fingerprint: pfad\0groesse\0sha\n plus \0encrypt\0<0|1>\n, sortiert */
void fm_bk_inhalt_fp(const fm_bk_datei_t *d, size_t n, int verschluesselt, char hex[65]);
int  fm_bk_url(const char *pfad, char *out, size_t cap);         /* Prozent-Kodierung ausser A-Za-z0-9-._~/ */
int  fm_bk_ll_wert(const char *json, char *out, size_t cap);     /* "value" einer LL-Antwort */
int  fm_bk_tzoffset(const char *wert, int *sek);                 /* "+02:00:00" -> 7200 */
int  fm_bk_loxname(const char *ip, const char *version, long long unix_utc, int offset_s, char *out, size_t cap);

#endif
