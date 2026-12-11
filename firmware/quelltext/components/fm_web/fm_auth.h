/* Admin-Passwort und Sitzungen der Einrichtungsseite (Spec P1a 4.3).
 * PBKDF2-HMAC-SHA256 mit 10.000 Runden: 600.000 dauerten auf dem klassischen
 * ESP32 rund zwei Minuten (Dach-Konzept 15.2), 10.000 sind dort etwa 2 s. */
#ifndef FM_AUTH_H
#define FM_AUTH_H
#include <stddef.h>
#include "esp_http_server.h"

#define FM_AUTH_MIN_LAENGE 10

int  fm_auth_admin_gesetzt(void);
int  fm_auth_admin_setzen(const char *pw);              /* 0 ok, -1 zu kurz oder Fehler */
int  fm_auth_pruefen(const char *pw);                   /* 1 richtig, 0 falsch, -2 gesperrt */
int  fm_auth_sperre_s(void);                            /* Sekunden bis zum naechsten Versuch */
int  fm_auth_sitzung_neu(httpd_req_t *req);             /* setzt das Cookie, 0 ok */
int  fm_auth_sitzung_ok(httpd_req_t *req);              /* 1 angemeldet (auch Fernwartung) */
int  fm_auth_fern(httpd_req_t *req);                    /* 1 = Aufruf aus der Fernwartung (Loopback, Token, erlaubter Pfad) */
/* 1 geaendert, 0 alt falsch, -2 gesperrt, -1 neu zu kurz, -3 Speicher */
int  fm_auth_admin_aendern(httpd_req_t *req, const char *alt, const char *neu);
void fm_auth_abmelden(httpd_req_t *req);

#endif
