/* Nicht gesicherte Dateien eines Backup-Laufs: Pfad und Grund sammeln, daraus
 * die Meldung (fw_nicht_gesichert_1/_2[_mehr], die ersten zwei Dateien mit Grund) und
 * das Detail (vollstaendige Liste) bauen. Dieselbe Form wie das Plugin
 * (FM::Backup::Fehlliste), Codes in fm_meldung.h. Seit 2026-11-03; vorher
 * stand nur die Zahl in der Meldung, Pfad und Status nur im Ringlog. */
#ifndef FM_BKFEHL_H
#define FM_BKFEHL_H
#include <stddef.h>
#include "cJSON.h"

enum { FM_BKF_HTTP, FM_BKF_STILL, FM_BKF_LANG, FM_BKF_ARCHIV };

typedef struct { char *pfad; int art; int status; } fm_bkf_t;
typedef struct { fm_bkf_t *f; size_t n, cap; } fm_bkf_liste_t;

/* Hoechstzahl gemerkter Eintraege - gezaehlt wird weiter beim Aufrufer, die
 * Meldung nennt den Rest "und N weitere". */
#define FM_BKF_MAX 40
/* Meldungstext (msg) hoechstens so viele Zeichen: Schluessel der Meldung am
 * Server, VARCHAR(190), samt "Miniserver <n>: " davor. */
#define FM_BKF_TEXT_MAX 170
/* Detail hoechstens so viele Byte (Server nimmt 2000 Zeichen). */
#define FM_BKF_DETAIL_MAX 1500

/* status nur bei FM_BKF_HTTP/FM_BKF_STILL; 0 = keine Antwort. pfad wird kopiert. */
int    fm_bkf_add(fm_bkf_liste_t *l, const char *pfad, int art, int status);
/* aus einem fsget-Ergebnis: status 0 = keine Antwort, sonst HTTP */
int    fm_bkf_add_http(fm_bkf_liste_t *l, const char *pfad, int status);
void   fm_bkf_frei(fm_bkf_liste_t *l);
/* Pfad ueber max Zeichen: Anfang, "…", Ende (Dateiname bleibt); UTF-8-sicher */
void   fm_bkf_kurz(const char *pfad, size_t max, char *out, size_t cap);
/* Meldung "{fehlend} von {gesamt} Dateien nicht gesichert: ..." - ohne
 * gemerkte Eintraege die alte fw_nicht_gesichert ohne Liste. */
cJSON *fm_bkf_meldung(const fm_bkf_liste_t *l, size_t fehlend, size_t gesamt);
/* Eine Zeile je Datei, "pfad (grund)" deutsch; Rest als "und N weitere". */
size_t fm_bkf_detail(const fm_bkf_liste_t *l, size_t fehlend, char *out, size_t cap);

#endif
