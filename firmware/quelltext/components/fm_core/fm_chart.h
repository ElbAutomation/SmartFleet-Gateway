/* Charts, Systemwerte und Elementpruefung des Gateways: Port von FM::Chart und
 * FM::Element (Spec 2026-10-09-esp32-p3b-charts, 4/5). Abruf und Uhr kommen
 * von aussen, damit alles auf dem Host testbar ist. Fixture:
 * tests/fixtures/esp_chart_faelle.json. */
#ifndef FM_CHART_H
#define FM_CHART_H
#include <stddef.h>

#define FM_CH_NAME          132   /* 32 Zeichen UTF-8 + NUL */
#define FM_CH_EINHEIT        52   /* 12 Zeichen UTF-8 + NUL */
#define FM_CH_AUSGAENGE_MAX  64   /* AUSGAENGE_MAX der Elementpruefung */
/* Schutzgrenze je /all-Antwort: hoechstens so viele numerische Ausgaenge
 * werden gelesen (Perl kennt keine; kein Loxone-Baustein kommt in die Naehe).
 * Darueber hinaus gilt "letzter Treffer gewinnt" nur unter den ersten 256. */
#define FM_CH_PARSE_MAX     256
#define FM_CH_INTERVALL     300
#define FM_CH_AUSFALL_MAX     3
#define FM_EL_LAUF_MAX       50
#define FM_EL_PAUSE_MS      100

typedef struct { char name[FM_CH_NAME]; double v; char e[FM_CH_EINHEIT]; } fm_ch_wert_t;
typedef struct { char name[FM_CH_NAME]; int zahl; } fm_ch_art_t;

int  fm_ch_name_ok(const char *s);                 /* [\p{L}\p{M}\p{N}\p{S}_]{1,32}, genaehert (Spec 5) */
int  fm_ch_ist_zahl(const char *s);                /* -?\d+(\.\d+)?([eE][-+]?\d+)? */
int  fm_ch_zahl_mit_einheit(const char *s, double *z, char e[FM_CH_EINHEIT]);
/* parse_all: -1 unlesbar, sonst Zahl der Werte (0 = lesbar, nichts Numerisches) */
int  fm_ch_parse_all(const char *body, size_t len, fm_ch_wert_t *aus, int max);
/* klassifizieren: -1 unlesbar, sonst Zahl der Eintraege */
int  fm_ch_klassifizieren(const char *body, size_t len, fm_ch_art_t aus[FM_CH_AUSGAENGE_MAX]);
/* FM::Chart::due; gesetzt = 0 heisst "kein Zeitpunkt" (sofort faellig).
 * naechster: am 5-Minuten-Fach ausgerichtet, anders als im Plugin (fm_chart.c) */
int  fm_ch_faellig(long long next, int gesetzt, long long now);
long long fm_ch_naechster(long long now, int ok);

/* Port von werte_lesen / anforderungen_lesen / FM::Element::abrufen; Rueckrufe
 * in der Reihenfolge, in der das Plugin seine Listen fuellt. */
typedef struct {
    const char *(*hole)(void *ctx, int msno, const char *b, size_t *len);  /* Rumpf oder NULL, gueltig bis zum naechsten Aufruf */
    void *ctx;
    long long (*jetzt)(void *ctx);
    long long frist;                                                      /* < 0: keine */
} fm_ch_abruf_t;
typedef struct { const char *b, *o; } fm_ch_ausw_t;
typedef int (*fm_ch_wert_fn)(void *ctx, const char *b, const char *o, double v, const char *e);
typedef struct { int fehlt, vollstaendig, naechster; } fm_ch_lauf_t;
int fm_ch_werte_lesen(int msno, const fm_ch_ausw_t *a, size_t n, int start, const fm_ch_abruf_t *ab,
                      fm_ch_wert_fn aus, void *octx, fm_ch_lauf_t *erg);              /* 0 ok, -1 kein Speicher */
typedef int (*fm_ch_antwort_fn)(void *ctx, size_t i, int lesbar, double v, const char *e);
int fm_ch_anforderungen_lesen(int msno, const fm_ch_ausw_t *a, size_t n, const fm_ch_abruf_t *ab,
                              fm_ch_antwort_fn antwort, void *actx, unsigned char *rest);   /* 0 ok, -1 kein Speicher */
typedef struct { int msno; const char *b, *typ; } fm_el_eintrag_t;
typedef int (*fm_el_ergebnis_fn)(void *ctx, size_t i, int ok, const fm_ch_art_t *arten, int n);
int fm_el_abrufen(const fm_el_eintrag_t *l, size_t n, const fm_ch_abruf_t *ab,
                  void (*pause)(void *ctx, int ms), void *pctx, fm_el_ergebnis_fn erg, void *ectx);  /* bearbeitet, -1 kein Speicher */

#endif
