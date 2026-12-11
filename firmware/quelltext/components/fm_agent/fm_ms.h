/* Miniserver: bis zu 8, im NVS (Schluessel ms1..ms8). Zugangsdaten bleiben auf
 * dem Geraet - nie ins Log, nie ueber /api zurueck, nie an den Server. Nur
 * private IPv4-Adressen (RFC 1918): Gegenstueck zu FM::Miniserver::ist_lokal()
 * - die Lizenz begrenzt Standorte, nicht Miniserver je Standort. */
#ifndef FM_MS_H
#define FM_MS_H
#include <stddef.h>
#include "cJSON.h"
#include "fm_http.h"

#define FM_MS_MAX 8

typedef struct {
    int  belegt;
    char name[64];
    char ip[16];
    int  port, port_https;
    int  https;
    char user[64], pass[64];
} fm_ms_t;

int  fm_ms_laden(fm_ms_t ms[FM_MS_MAX]);                  /* Anzahl belegter Plaetze */
int  fm_ms_speichern(int msno, const fm_ms_t *m, char *fehler, size_t cap);  /* msno 1..8, 0 ok */
int  fm_ms_loeschen(int msno);
int  fm_ms_ip_privat(const char *ip);
void fm_ms_basis(const fm_ms_t *m, char *out, size_t cap); /* "https://ip:port" */
/* Verbindungstest: {erreichbar, anmeldung, firmware, umleitung_https, status} */
void fm_ms_test(const fm_ms_t *m, cJSON *ergebnis);
/* Antwort auf jdev/cfg/ip: 1, wenn der Miniserver den Benutzer als Admin
 * annimmt (Code 200 im LL-Objekt, wie ajax-check-miniserver.cgi) */
int  fm_ms_admin(const fm_http_antwort_t *a);

#endif
