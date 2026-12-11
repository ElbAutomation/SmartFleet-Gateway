/* 7z im Datenstrom (Spec 2026-10-06-esp32-p2-backup, Abschnitt 5). Die
 * Rechenbausteine liefert der Aufrufer: auf dem Geraet ROM-Deflate und
 * mbedTLS (Hardware), auf dem Host zlib und libsodium. */
#ifndef FM_7Z_H
#define FM_7Z_H
#include <stddef.h>
#include <stdint.h>

#define FM_7Z_SHA_ZUSTAND 256   /* Platz fuer den SHA-256-Zustand des Aufrufers */

typedef int (*fm_7z_aus_fn)(void *ctx, const uint8_t *p, size_t n);   /* 0 ok */

typedef struct {
    void *ctx;
    int  (*deflate_start)(void *ctx);                    /* neuer roher Deflate-Strom, Stufe 1 */
    int  (*deflate)(void *ctx, const uint8_t *in, size_t n, int ende, fm_7z_aus_fn aus, void *aus_ctx);
    int  (*aes_cbc)(void *ctx, const uint8_t key[32], uint8_t iv[16], uint8_t *buf, size_t n); /* in place, n % 16 == 0 */
    void (*sha_start)(void *ctx, void *z);
    void (*sha_upd)(void *ctx, void *z, const uint8_t *p, size_t n);
    void (*sha_ende)(void *ctx, void *z, uint8_t out[32]);
    void (*zufall)(void *ctx, uint8_t *out, size_t n);
    void *(*mem)(void *ctx, size_t n);                   /* grosse Bloecke (PSRAM) */
    void (*frei)(void *ctx, void *p);
} fm_7z_mittel_t;

typedef struct fm_7z fm_7z_t;

/* Gibt sofort 32 Nullbytes aus (Platz fuer den Startkopf). kopie: Methode Copy statt Deflate. */
/* key NULL: ohne 7zAES (Backups mit dem Passwort Tresor, fm_sfx1.h verschluesselt danach) */
fm_7z_t *fm_7z_neu(const fm_7z_mittel_t *m, const uint8_t key[32], int kopie, fm_7z_aus_fn aus, void *aus_ctx);
int  fm_7z_datei(fm_7z_t *z, const char *name_utf8);          /* ohne fuehrenden '/' */
int  fm_7z_daten(fm_7z_t *z, const uint8_t *p, size_t n);
int  fm_7z_datei_weg(fm_7z_t *z);                             /* offene Datei zuruecknehmen, nur ohne Daten */
int  fm_7z_datei_ende(fm_7z_t *z, uint8_t sha[32], uint64_t *groesse);
/* Kopf ausgeben, Startkopf und Gesamtgroesse liefern; -1 ohne ein Datenbyte */
int  fm_7z_ende(fm_7z_t *z, uint8_t kopf[32], uint64_t *gesamt);
void fm_7z_frei(fm_7z_t *z);

#endif
