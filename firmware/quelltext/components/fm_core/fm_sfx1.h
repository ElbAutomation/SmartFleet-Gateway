/* SFX1-Writer fuer Backups mit dem Passwort Tresor (Spec
 * 2026-10-21-backup-tresor-design.md, 4.2) - dasselbe Format wie
 * server/lib/Chiffrat.php und agent/bin/fm_sfx1.php:
 *
 *   Kopf (25 Byte):  "SFX1" | 0x01 | Datei-ID (16) | Segmentgroesse (uint32 BE)
 *   je Segment:      Laenge (uint32 BE) | Nonce (24) | XChaCha20-Poly1305
 *   Zusatzdaten:     Kopf | Segmentnummer (uint32 BE) | Ende-Flag
 *
 * Der Inhalt ist das 7z ab Byte 32 (fm_7z ohne AES); den Startkopf kennt das
 * Gateway erst am Ende, er geht verschluesselt mit backup/complete:
 * Nonce (24) | XChaCha20-Poly1305(Startkopf), Zusatzdaten "SFK1" | Kopf.
 * Den Dateischluessel K erzeugt fm_sfx1_neu; er verlaesst die Struktur nur
 * versiegelt fuer den Tresor (fm_sfx1_siegel). */
#ifndef FM_SFX1_H
#define FM_SFX1_H
#include <stddef.h>
#include <stdint.h>
#include "fm_tresor.h"

#define FM_SFX1_KOPF 25
#define FM_SFX1_STARTKOPF 72          /* verschluesselter 7z-Startkopf */

typedef int (*fm_sfx1_aus_fn)(void *ctx, const uint8_t *p, size_t n);   /* 0 ok */
typedef struct fm_sfx1 fm_sfx1_t;

/* segment: 1 KiB bis 1 MiB; mem/frei fuer die beiden Segmentpuffer (PSRAM).
 * Erzeugt K und den Kopf. NULL bei Speichermangel oder Fehler. */
fm_sfx1_t *fm_sfx1_neu(size_t segment, void *(*mem)(size_t), void (*frei)(void *));
/* Ziel der Ausgabe setzen und den Kopf dorthin schreiben (das Siegel geht
 * vorher mit backup/init, die Ausgabe erst danach); 0 ok */
int  fm_sfx1_beginnen(fm_sfx1_t *s, fm_sfx1_aus_fn aus, void *ctx);
/* 7z ab Byte 32; ein volles Segment bleibt zurueck, bis klar ist, ob es das letzte ist */
int  fm_sfx1_daten(fm_sfx1_t *s, const uint8_t *p, size_t n);
/* letztes Segment hinaus, Startkopf verschluesseln; 0 ok, -1 ohne Daten oder Fehler */
int  fm_sfx1_ende(fm_sfx1_t *s, const uint8_t startkopf[32], uint8_t out[FM_SFX1_STARTKOPF]);
/* K (als Base64url) fuer den Tresor versiegelt, Format 1; 0 ok */
int  fm_sfx1_siegel(fm_sfx1_t *s, const fm_tresor_mittel_t *m, const uint8_t enc_pub[32], char *out, size_t cap);
void fm_sfx1_frei(fm_sfx1_t *s);       /* nullt K */

#endif
