/* Duenne Huelle um esp_http_client fuer Server und Miniserver.
 *
 * Zum SERVER mit Zertifikatspruefung ueber das Buendel (ausser "l":1, Server
 * auf einem LoxBerry - dann tragen die Ed25519-Signaturen die Echtheit).
 * Zum MINISERVER ohne Pruefung: selbst ausgestelltes Zertifikat, Ansprache
 * ueber die IP (wie FM::Miniserver). Weiterleitungen werden NICHT verfolgt,
 * damit der Verbindungstest eine Umleitung auf HTTPS erkennen kann. */
#ifndef FM_HTTP_H
#define FM_HTTP_H
#include <stddef.h>
#include <stdint.h>
#include "fm_sig.h"

typedef struct {
    int status;           /* HTTP-Status, 0 = keine Verbindung */
    char *body;           /* NUL-terminiert, mit fm_http_frei() freigeben */
    size_t len;
    int abgeschnitten;    /* 1, wenn der Rumpf laenger als max war */
    char sig[100];        /* Header X-FM-Sig */
    char location[200];   /* Header Location */
    char retry_after[16]; /* Header Retry-After (HTTP 429 der Application Firewall des Miniservers) */
} fm_http_antwort_t;

/* Basic Auth, wenn user gesetzt. tls_pruefen: 1 = Buendel, 0 = ohne. 0 ok (auch bei HTTP-Fehlerstatus). */
int  fm_http_get(const char *url, const char *user, const char *pass, int tls_pruefen,
                 size_t max, fm_http_antwort_t *a);
/* JSON-POST, optional mit Signatur-Headern. */
int  fm_http_post_json(const char *url, const char *body, size_t len, const fm_sig_headers_t *h,
                       int tls_pruefen, size_t max, fm_http_antwort_t *a);
void fm_http_frei(fm_http_antwort_t *a);
/* Eigene Seite ueber Loopback fuer die Fernwartung (Spec P4b 15.3):
 * http://127.0.0.1/api/<pfad> mit Kopfzeile X-FM-Fern. methode GET/POST,
 * body nur bei POST (NULL = {}). Zaehlt nicht fuer den Verbindungswaechter. */
int  fm_http_lokal(const char *methode, const char *pfad, const char *body, const char *token, size_t max,
                   fm_http_antwort_t *a);

/* Sitzung zu EINEM Miniserver: eine Verbindung mit Keep-alive fuer mehrere
 * GET-Abfragen. Jede neue TLS-Verbindung kostet auf dem ESP32 Sekunden
 * Rechenzeit (mbedTLS); ein Sammellauf stellt ein Dutzend Abfragen. Ohne
 * Pruefung des Zertifikats, wie fm_http_get() zum Miniserver. */
typedef struct fm_http_sitzung fm_http_sitzung_t;
fm_http_sitzung_t *fm_http_sitzung_neu(const char *basis, const char *user, const char *pass);
int  fm_http_sitzung_get(fm_http_sitzung_t *s, const char *pfad, size_t max, fm_http_antwort_t *a);
void fm_http_sitzung_ende(fm_http_sitzung_t *s);
/* Verbindung schliessen, die Sitzung bleibt: vor einer laengeren Pause - der
 * Miniserver trennt sie sonst, und die naechste Abfrage scheitert. */
void fm_http_sitzung_trennen(fm_http_sitzung_t *s);
/* Wie fm_http_sitzung_get, der Rumpf einer 200-Antwort geht stueckweise an cb
 * (0 = weiter). a->len = Bytes, a->status. 0 ok, -1 Verbindung oder cb-Fehler. */
int  fm_http_sitzung_strom(fm_http_sitzung_t *s, const char *pfad, int (*cb)(void *arg, const uint8_t *p, size_t n),
                           void *arg, fm_http_antwort_t *a);

/* Gehaltene Verbindung zum SERVER fuer viele signierte POSTs (Backup). */
typedef struct fm_http_post_sitzung fm_http_post_sitzung_t;
fm_http_post_sitzung_t *fm_http_post_sitzung_neu(const char *url, int tls_pruefen);
int  fm_http_post_sitzung_post(fm_http_post_sitzung_t *s, const char *url, const char *body, size_t len,
                               const fm_sig_headers_t *h, size_t max, fm_http_antwort_t *a);
void fm_http_post_sitzung_ende(fm_http_post_sitzung_t *s);

#endif
