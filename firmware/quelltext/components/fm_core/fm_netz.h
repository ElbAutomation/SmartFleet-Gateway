/* Netzwerk ohne Taster (Spec 2026-10-11-esp32-p4b-fernwartung, 14): Pruefung
 * einer neuen Netzkonfiguration (Seite und net.set), Probezeit nach dem
 * Uebernehmen und das WLAN-Passwort aus dem Browser der Fernwartung. Ohne
 * Netz und ohne Uhr - auf dem Host getestet in tests/esp32/t_netz.c. */
#ifndef FM_NETZ_H
#define FM_NETZ_H
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

typedef struct {
    char modus[5];        /* "wlan" | "lan" */
    char ssid[33];
    char pass[65];
    int  dhcp;            /* nur LAN; WLAN immer DHCP */
    char ip[16], maske[16], gateway[16], dns[16];
} fm_netcfg_t;

/* Dotted-Quad ohne fuehrende Nullen; 0 ok (a in Host-Reihenfolge) */
int fm_netz_ip4(const char *s, uint32_t *a);

/* Host-Kopf gegen DNS-Rebinding (Review P1a): IPv4-Adresse oder der eigene
 * mDNS-Name (Gross/klein egal), jeweils mit oder ohne Port. 1 = erlaubt. */
int fm_netz_host_ok(const char *host, const char *mdns);

/* {modus, dhcp, ip, maske, gateway, dns, ssid} -> c. pass: entschluesseltes
 * neues WLAN-Passwort oder NULL; ohne Passwort bei gleicher SSID wie in alt
 * bleibt das bisherige. 0 ok, -1 mit Feldnamen in code (modus, ssid, pass,
 * ip, maske, gateway, dns). */
int fm_netz_aus_json(const cJSON *o, const char *pass, const fm_netcfg_t *alt, fm_netcfg_t *c, char *code, size_t cap);

/* Fuer net.get und GET /api/netz: alles ausser dem Passwort, das nur als
 * "pass": true/false. Aufrufer gibt frei. */
cJSON *fm_netz_json(const fm_netcfg_t *c);

/* Probezeit: jede HTTP-Antwort von Server oder Miniserver besteht sie, ohne
 * Antwort nach FM_NP_GRENZE_S Laufzeit faellt das Geraet zurueck. Zeit =
 * Laufzeit in Sekunden. */
#define FM_NP_GRENZE_S 300
typedef struct { int aktiv; long long start; } fm_np_t;
void      fm_np_start(fm_np_t *p, long long t);
int       fm_np_ok(fm_np_t *p, long long t, long long *dauer);   /* 1 = eben bestanden */
int       fm_np_pruefen(fm_np_t *p, long long t, int laeuft);    /* 1 = Rueckfall faellig; laeuft 0 haelt die Frist an */
long long fm_np_rest(const fm_np_t *p, long long t);

/* pass_k aus dem Browser (FMTunnel.netzBox): base64url(iv 16 | AES-256-CTR |
 * HMAC-SHA256 32), ke/km = HMAC(K, "smartfleet-netz-enc"/"-mac"). 0 ok (out
 * NUL-terminiert), -1 Format oder Puffer, -2 Tag falsch. */
int fm_netz_box_oeffnen(const uint8_t k[32], const char *b64,
                        int (*aes_ecb)(void *ctx, const uint8_t key[32], const uint8_t in[16], uint8_t out[16]),
                        void *ctx, char *out, size_t cap);

#endif
