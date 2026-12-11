/* Passwort-Tresor des Gateways (Spec 2026-10-09-esp32-p4a-tresor) - Port der
 * Rechenteile von FM::Vault (Plugin). Byteformat des Siegels identisch:
 * 0x01 | eph_pub(32) | iv(16) | AES-256-CTR(klartext) | HMAC-SHA256(kopf, mk),
 * Base64url; Schluessel aus X25519 + HKDF-SHA256 (Info smartfleet-vault-v1).
 * Zufall und AES kommen von aussen: am Geraet mbedTLS, im Host-Test eine
 * Referenz-AES (libsodium hat kein AES-CTR). */
#ifndef FM_TRESOR_H
#define FM_TRESOR_H
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

typedef struct {
    void (*zufall)(void *ctx, uint8_t *p, size_t n);
    int  (*aes_ecb)(void *ctx, const uint8_t key[32], const uint8_t in[16], uint8_t out[16]); /* 0 ok */
    void *ctx;
} fm_tresor_mittel_t;

void   fm_tresor_hkdf(const uint8_t *ikm, size_t ikm_n, const char *info, uint8_t *out, size_t n);
/* Laenge des Siegels (Base64url, ohne NUL) fuer einen Klartext der Laenge n */
size_t fm_tresor_siegel_laenge(size_t klartext_n);
/* 0 ok, -1 Puffer zu klein, Nullpunkt als Empfaenger oder AES-Fehler */
int    fm_tresor_versiegeln(const fm_tresor_mittel_t *m, const uint8_t enc_pub[32],
                            const uint8_t *klar, size_t n, char *out, size_t cap);
/* Gegenstueck (Tests, Diagnose): 0 ok, -1 Format, MAC oder Puffer */
int    fm_tresor_oeffnen(const fm_tresor_mittel_t *m, const uint8_t priv[32], const char *siegel,
                         uint8_t *out, size_t cap, size_t *n);
/* Signatur der Identitaet ueber den Verschluesselungsschluessel; 1 = gueltig */
int    fm_tresor_enc_pruefen(const uint8_t ident_pub[32], const char *site, long long version,
                             const char *enc_pub_b64u, const char *enc_sig_b64u);
/* Klartext wie JSON::PP->canonical->utf8; 0 ok, -1 ungueltiges UTF-8 oder Puffer zu klein */
int    fm_tresor_ms_klartext(int msno, const char *name, const char *user, const char *pass, char *out, size_t cap);
int    fm_tresor_tunnel_klartext(const char *pass, char *out, size_t cap);
/* Aenderungs-Hash: HMAC-SHA256 ueber den Klartext, Schluessel der Geraete-Seed */
void   fm_tresor_hash(const uint8_t seed[32], const char *klartext, char hex[65]);
/* PBKDF2-HMAC-SHA256, 32 Byte; fortschritt alle 10000 Runden (darf NULL sein) */
void   fm_tresor_pbkdf2(const char *pw, const char *salt, uint32_t runden, uint8_t out[32],
                        void (*fortschritt)(void *ctx, uint32_t runde), void *ctx);
int    fm_tresor_utf8_gueltig(const char *s);   /* 1 = gueltig (ohne Surrogate, ohne Ueberlaenge) */

/* ---- Pin, Korb, Namen (Spec 5.2-5.5, wie FM::Vault) ---- */
#define FM_TRESOR_TEXTVERSION 1
#define FM_TRESOR_MAX 10                 /* 8 Miniserver + tunnel + Reserve */

typedef struct { char ident_pub[48], enc_pub[48], site[100]; long long version; int belegt; } fm_tresor_pin_t;
typedef enum { FM_PIN_KEINER, FM_PIN_GEPINNT, FM_PIN_OK, FM_PIN_IDENTITAET, FM_PIN_SIGNATUR } fm_pin_erg_t;
/* *geaendert = 1, wenn der Pin gespeichert werden muss */
fm_pin_erg_t fm_tresor_pin_pruefen(fm_tresor_pin_t *pin, const char *site, const cJSON *vault, int *geaendert);
char *fm_tresor_pin_json(const fm_tresor_pin_t *pin);               /* cJSON_free */
int   fm_tresor_pin_aus_json(fm_tresor_pin_t *pin, const char *json); /* -1 unlesbar */
int   fm_tresor_pin_enc(const fm_tresor_pin_t *pin, uint8_t enc[32]); /* 0 ok */

typedef struct { char key[16]; char *cipher; long long version; char hash[65]; } fm_tresor_eintrag_t;
typedef struct {
    fm_tresor_eintrag_t e[FM_TRESOR_MAX]; int n;
    struct { char key[16]; char hash[65]; } h[FM_TRESOR_MAX]; int nh;
    int widerruf;
} fm_tresor_korb_t;
void   fm_tresor_korb_frei(fm_tresor_korb_t *k);
int    fm_tresor_korb_aus_json(fm_tresor_korb_t *k, const char *json);   /* unlesbar -> leer, -1 */
char  *fm_tresor_korb_json(const fm_tresor_korb_t *k);                   /* cJSON_free */
int    fm_tresor_soll_einreihen(const fm_tresor_korb_t *k, const char *key, const char *hash); /* 1 = einreihen */
/* uebernimmt cipher (auch im Fehlerfall); 0 ok, -1 Korb voll */
int    fm_tresor_einreihen(fm_tresor_korb_t *k, const char *key, char *cipher, long long version, const char *hash);
cJSON *fm_tresor_rumpf(const fm_tresor_korb_t *k);    /* Liste fuer "vault" oder NULL bei leerem Korb */
/* vault_ok gegen den gesendeten Rumpf (NULL = nichts gesendet, nichts quittiert); 1 = Korb geaendert */
int    fm_tresor_quittung(fm_tresor_korb_t *k, const cJSON *vault_ok, const cJSON *gesendet);
void   fm_tresor_widerrufen(fm_tresor_korb_t *k);      /* leeren + widerruf = 1 */
void   fm_tresor_merker_verwerfen(fm_tresor_korb_t *k);
void   fm_tresor_leeren(fm_tresor_korb_t *k);          /* Eintraege und Merker, widerruf bleibt */
/* vault_namen filtern: nur ms[0-9]{1,3} mit Text, hoechstens 190 Byte; NULL ohne Objekt */
cJSON *fm_tresor_namen(const cJSON *roh);

#endif
