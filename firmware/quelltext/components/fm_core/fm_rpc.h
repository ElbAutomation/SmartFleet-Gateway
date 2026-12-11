/* Fernwartungssitzung des Gateways (Spec 2026-10-11-esp32-p4b-fernwartung):
 * Pruefung des Auftrags rpc_open und Sitzungszustand, ohne Netz und ohne Uhr
 * (die Zeit kommt von aussen) - auf dem Host getestet in tests/esp32/t_rpc.c. */
#ifndef FM_RPC_H
#define FM_RPC_H
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

#define FM_RPC_LAUFZEIT 21600   /* wie FM::Tunnel::ABLAUF_SEK */
#define FM_RPC_FENSTER  300     /* nur aelter wird verworfen, wie FM::Tunnel::zeitfenster_ok */

typedef struct { long long id; long long ablauf; int offen; char ende[24]; } fm_rpc_sitzung_t; /* ablauf 0 = dauerhaft */

/* HMAC-SHA256(k, nonce LF geraet LF zweck LF ts) als Hex klein; 0 ok */
int fm_rpc_hmac_hex(const uint8_t k[32], const char *nonce, const char *geraet, const char *zweck,
                    const char *ts, char hex[65]);

/* job = Auftrag aus der Sync-Antwort {id, type, payload}; k NULL = kein
 * Fernwartungs-Passwort. 0: s geoeffnet; -1: abgelehnt, Code in code
 * (auftrag_unvollstaendig, riegel_geschlossen, kein_tunnelpasswort,
 * zeitfenster_abgelaufen, hmac_falsch). */
int fm_rpc_oeffnen_pruefen(const cJSON *job, int riegel, const uint8_t *k, const char *geraet,
                           long long jetzt, fm_rpc_sitzung_t *s, char *code, size_t cap);

#define FM_RPC_MAX_AUFRUFE    4
#define FM_RPC_MAX_ERGEBNISSE 8
#define FM_RPC_DATEN_MAX      (48 * 1024)

/* 1: Ablauf erreicht, Sitzung zu mit Grund "zeitlimit" (ablauf 0 nie) */
int  fm_rpc_abgelaufen(fm_rpc_sitzung_t *s, long long jetzt);
/* Sitzung zu; der erste Grund bleibt stehen */
void fm_rpc_beenden(fm_rpc_sitzung_t *s, const char *grund);

typedef struct { long long id; char m[16]; cJSON *p; } fm_rpc_aufruf_t;   /* p: eigene Kopie oder NULL */
typedef struct { fm_rpc_aufruf_t a[FM_RPC_MAX_AUFRUFE]; int n; int intervall; char ende[24]; } fm_rpc_antwort_t;
/* Antwort von api/rpc.php; Intervall auf 1..60 s begrenzt (fehlt/unter 1: 20).
 * 0 ok, -1 kein Objekt (an ist dann leer und muss nicht freigegeben werden). */
int  fm_rpc_antwort_lesen(const char *json, size_t len, fm_rpc_antwort_t *an);
int  fm_rpc_antwort_aus(const cJSON *j, fm_rpc_antwort_t *an);   /* dasselbe aus geparstem JSON */
void fm_rpc_antwort_frei(fm_rpc_antwort_t *an);
int  fm_rpc_methode_bekannt(const char *m);            /* Allowlist, 1 = bekannt */
int  fm_rpc_params_ok(const char *m, const cJSON *p);  /* 1 = gueltig */

/* Pfade der Gateway-Seite, die die Fernwartung aufrufen darf (m GET/POST,
 * pfad ohne "/api/"); 1 = erlaubt. Spec P4b 15.2 */
#define FM_FERN_RUMPF_MAX 8192
#define FM_FERN_STUECK    24576   /* web.datei: Bytes je Stueck */
int  fm_fern_erlaubt(const char *m, const char *pfad);
/* web.datei: Bytes [ab, ab + FM_FERN_STUECK) von d als Standard-Base64 nach
 * out (NUL-terminiert), *ende = erstes Byte danach. 0 ok, -1 ab hinter dem
 * Ende oder out zu klein (noetig: 32773 Byte fuer ein volles Stueck). */
int  fm_fern_stueck(const uint8_t *d, size_t groesse, size_t ab, char *out, size_t cap, size_t *ende);

/* Rumpf fuer api/rpc.php: sitzung, ablauf, [fehler], [ende], ergebnisse.
 * ergebnisse wird uebernommen (NULL = leere Liste). cJSON_free; NULL bei Speichermangel. */
char  *fm_rpc_anfrage(const fm_rpc_sitzung_t *s, const char *fehler, cJSON *ergebnisse);
/* {id, ok:true, daten}; daten wird uebernommen, ueber DATEN_MAX -> Fehler "zu_gross" */
cJSON *fm_rpc_ergebnis_ok(long long id, cJSON *daten);
cJSON *fm_rpc_ergebnis_fehler(long long id, const char *code);

#endif
