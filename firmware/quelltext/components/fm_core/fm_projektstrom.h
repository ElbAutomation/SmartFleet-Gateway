/* Projektdatei im Strom (Spec 2026-10-08-esp32-p3a-projektdatei, 3.3-3.6):
 * gepackte Datei (ZIP oder bare LoxCC) hinein, entpackte .Loxone hinaus an eine
 * Senke; nebenher sha256, Groesse und die ersten 8 KB fuer die Kopfangaben.
 * Deflate kommt von aussen (Geraet: ROM-tinfl, Host: zlib). */
#ifndef FM_PROJEKTSTROM_H
#define FM_PROJEKTSTROM_H
#include "fm_senke.h"

typedef struct {
    void *(*neu)(void);
    int  (*schreiben)(void *z, const uint8_t *in, size_t n, fm_senke_fn aus, void *actx);  /* 0 ok, -1 Fehler */
    int  (*ende)(void *z);                                                                 /* 0 = Deflate-Strom zu Ende */
    void (*frei)(void *z);
} fm_inflate_t;

#define FM_PS_KOPF 8192
#define FM_PS_TAKT 65536   /* Fortschritt je so viele Byte der Ausgabe */

typedef struct fm_ps fm_ps_t;

/* ist_zip: 1 = .zip, 0 = .loxcc; senke darf NULL sein (nur Hash); verwerfen:
 * so viele Bytes der Ausgabe nicht an die senke (Fortsetzen eines Uploads) */
fm_ps_t *fm_ps_neu(int ist_zip, const fm_inflate_t *inf, fm_senke_fn senke, void *sctx, long long verwerfen);
/* Rueckruf je FM_PS_TAKT Byte der Ausgabe - im Geraet fuer den Watchdog: aus
 * wenigen KB Eingabe koennen viele MB Ausgabe werden */
void fm_ps_fortschritt(fm_ps_t *p, void (*fn)(void *ctx), void *ctx);
int  fm_ps_schreiben(fm_ps_t *p, const uint8_t *d, size_t n);
int  fm_ps_ende(fm_ps_t *p, char sha[65], long long *groesse);
const char *fm_ps_fehler(const fm_ps_t *p);
const char *fm_ps_kopf(const fm_ps_t *p, size_t *n);
void fm_ps_frei(fm_ps_t *p);
int  fm_ps_art(const char *name);

#endif
