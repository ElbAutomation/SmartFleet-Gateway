/* Charts, Systemwerte und Elementpruefung (Spec 2026-10-09-esp32-p3b-charts, 2-4):
 * Minutentakt im Sammler-Task, nie gleichzeitig mit der Telemetrie. Je Schritt
 * Einzelanforderungen, Elementpruefung, bei Faelligkeit Charts - wie
 * fm_chart.pl; Ergebnisse als cr/ep/ch in den Spool. Eine Verbindung zum
 * Miniserver zur Zeit, beim Wechsel des Miniservers neu. */
#include "fm_chart_schritt.h"
#include "fm_agent.h"
#include "fm_chart.h"
#include "fm_chartliste.h"
#include "fm_gross.h"
#include "fm_http.h"
#include "fm_ms.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

#define BUDGET  40             /* s je Schritt, LAUF_BUDGET des Plugins */
#define TEIL_CR 50
#define TEIL_EP 50
#define TEIL_CH 200            /* Spool hat 256 KB (Spec 4) */
#define ALL_MAX (64 * 1024)

static const char *TAG = "fm_chart";
static SemaphoreHandle_t s_sperre;
static fm_cl_liste_t s_auswahl, s_anf, s_pruef;
static long long s_next;
static int s_next_gesetzt;
typedef struct { int start, fehlt_gemeldet, budget_gemeldet; } ms_stand_t;
static ms_stand_t s_stand[FM_MS_MAX];
static unsigned s_stack_min;       /* kleinste Stackreserve nach einem Schritt, Byte */
static long long s_schritt_ts;

void fm_chart_init(void)
{
    if (!s_sperre) s_sperre = xSemaphoreCreateMutex();
}

void fm_chart_sync(const cJSON *ans)
{
    if (!s_sperre) return;
    fm_cl_wert_t *w;
    fm_cl_typ_t *t;
    int n;
    if ((n = fm_cl_werte(cJSON_GetObjectItemCaseSensitive(ans, "charts_auswahl"), &w)) >= 0) {
        xSemaphoreTake(s_sperre, portMAX_DELAY);
        fm_cl_setzen(&s_auswahl, w, (size_t)n, sizeof *w);
        xSemaphoreGive(s_sperre);
    }
    if ((n = fm_cl_werte(cJSON_GetObjectItemCaseSensitive(ans, "chart_anforderungen"), &w)) >= 0) {
        xSemaphoreTake(s_sperre, portMAX_DELAY);
        fm_cl_setzen(&s_anf, w, (size_t)n, sizeof *w);
        xSemaphoreGive(s_sperre);
    }
    if ((n = fm_cl_typen(cJSON_GetObjectItemCaseSensitive(ans, "element_pruefung"), &t)) >= 0) {
        xSemaphoreTake(s_sperre, portMAX_DELAY);
        fm_cl_setzen(&s_pruef, t, (size_t)n, sizeof *t);
        xSemaphoreGive(s_sperre);
    }
}

static void *kopie(fm_cl_liste_t *l, size_t *n, unsigned *gen)
{
    xSemaphoreTake(s_sperre, portMAX_DELAY);
    void *k = fm_cl_kopie(l, n, gen);
    xSemaphoreGive(s_sperre);
    return k;
}

static void behalten(fm_cl_liste_t *l, unsigned gen, const unsigned char *b)
{
    xSemaphoreTake(s_sperre, portMAX_DELAY);
    fm_cl_behalten(l, gen, b);
    xSemaphoreGive(s_sperre);
}

/* ---- Abruf beim Miniserver ---------------------------------------------------- */

typedef struct {
    fm_ms_t *ms;
    int msno;                    /* zu ihm gehoert die offene Sitzung */
    fm_http_sitzung_t *s;
    fm_http_antwort_t a;
    int hat_a;
} abruf_t;

static int belegt(const abruf_t *c, int msno) { return msno >= 1 && msno <= FM_MS_MAX && c->ms[msno - 1].belegt; }

static const char *hole(void *ctx, int msno, const char *b, size_t *len)
{
    abruf_t *c = ctx;
    if (c->hat_a) { fm_http_frei(&c->a); c->hat_a = 0; }
    if (!belegt(c, msno)) return NULL;
    if (c->s && c->msno != msno) { fm_http_sitzung_ende(c->s); c->s = NULL; }
    if (!c->s) {
        char basis[64];
        fm_ms_basis(&c->ms[msno - 1], basis, sizeof basis);
        c->s = fm_http_sitzung_neu(basis, c->ms[msno - 1].user, c->ms[msno - 1].pass);
        if (!c->s) return NULL;
        c->msno = msno;
    }
    char pfad[96];
    snprintf(pfad, sizeof pfad, "/jdev/sps/io/%s/all", b);
    esp_task_wdt_reset();
    int rc = fm_http_sitzung_get(c->s, pfad, ALL_MAX, &c->a);
    c->hat_a = 1;
    esp_task_wdt_reset();
    /* 404: Baustein nicht mehr im Programm - und ein Punkt bei der Application
     * Firewall des Miniservers (fm_firewall.h) */
    if (c->a.status == 404 || c->a.status == 429)
        ESP_LOGW(TAG, "Miniserver %d: Baustein %s: HTTP %d", msno, b, c->a.status);
    if (rc != 0 || c->a.status != 200 || c->a.abgeschnitten || !c->a.body) return NULL;
    *len = c->a.len;
    return c->a.body;
}

static long long uhr(void *ctx) { (void)ctx; return (long long)time(NULL); }

static void pause_ms(void *ctx, int ms) { (void)ctx; vTaskDelay(pdMS_TO_TICKS(ms)); esp_task_wdt_reset(); }

/* ---- Spool in Teilen -------------------------------------------------------- */

typedef struct { cJSON *rec, *arr; const char *feld; int n, max; long long ts; } teil_t;

static void teil_raus(teil_t *t)
{
    if (t->rec && t->n) fm_agent_spool_anhaengen(t->rec);
    cJSON_Delete(t->rec);
    t->rec = NULL;
    t->n = 0;
}

static void teil_add(teil_t *t, cJSON *o)
{
    if (!t->rec) {
        t->rec = cJSON_CreateObject();
        if (t->rec) cJSON_AddNumberToObject(t->rec, "ts", (double)t->ts);
        t->arr = t->rec ? cJSON_AddArrayToObject(t->rec, t->feld) : NULL;
        if (!t->arr) {   /* kein Speicher: Eintrag verwerfen statt verlieren */
            cJSON_Delete(t->rec);
            t->rec = NULL;
            cJSON_Delete(o);
            return;
        }
    }
    if (!o || !cJSON_AddItemToArray(t->arr, o)) { cJSON_Delete(o); return; }
    if (++t->n >= t->max) teil_raus(t);
}

/* ---- Einzelanforderungen ------------------------------------------------------ */

typedef struct { teil_t *t; int msno; const fm_cl_wert_t *l; const size_t *idx; } anf_ctx_t;

static void cr_eintrag(teil_t *t, int msno, const fm_cl_wert_t *e, int lesbar, double v, const char *ein)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "msno", msno);
    cJSON_AddStringToObject(o, "b", e->b);
    cJSON_AddStringToObject(o, "o", e->o);
    if (lesbar) cJSON_AddNumberToObject(o, "v", v); else cJSON_AddNullToObject(o, "v");
    if (lesbar && ein && *ein) cJSON_AddStringToObject(o, "e", ein);
    teil_add(t, o);
}

static int anf_antwort(void *ctx, size_t i, int lesbar, double v, const char *e)
{
    anf_ctx_t *c = ctx;
    cr_eintrag(c->t, c->msno, &c->l[c->idx[i]], lesbar, v, e);
    return 0;
}

static void anforderungen(abruf_t *c, const fm_ch_abruf_t *ab, long long now)
{
    size_t n;
    unsigned gen;
    fm_cl_wert_t *l = kopie(&s_anf, &n, &gen);
    if (!l) return;
    unsigned char *rest = heap_caps_calloc(n, 1, MALLOC_CAP_SPIRAM);
    size_t *idx = heap_caps_calloc(n, sizeof *idx, MALLOC_CAP_SPIRAM);
    fm_ch_ausw_t *a = heap_caps_calloc(n, sizeof *a, MALLOC_CAP_SPIRAM);
    unsigned char *lr = heap_caps_calloc(n, 1, MALLOC_CAP_SPIRAM);
    teil_t t = { .feld = "cr", .max = TEIL_CR, .ts = now };
    if (rest && idx && a && lr) {
        /* je Miniserver, aufsteigend nach Nummer wie das Plugin */
        for (int m = -1;;) {
            int naechste = -1;
            for (size_t i = 0; i < n; i++) if (l[i].msno > m && (naechste < 0 || l[i].msno < naechste)) naechste = l[i].msno;
            if (naechste < 0) break;
            m = naechste;
            size_t k = 0;
            for (size_t i = 0; i < n; i++) if (l[i].msno == m) { idx[k] = i; a[k].b = l[i].b; a[k].o = l[i].o; k++; }
            if (!belegt(c, m)) {
                for (size_t j = 0; j < k; j++) cr_eintrag(&t, m, &l[idx[j]], 0, 0, NULL);
                continue;
            }
            memset(lr, 0, k);
            anf_ctx_t ac = { &t, m, l, idx };
            fm_ch_anforderungen_lesen(m, a, k, ab, anf_antwort, &ac, lr);
            for (size_t j = 0; j < k; j++) if (lr[j]) rest[idx[j]] = 1;
        }
        teil_raus(&t);
        behalten(&s_anf, gen, rest);
    }
    teil_raus(&t);
    heap_caps_free(lr);
    heap_caps_free(a);
    heap_caps_free(idx);
    heap_caps_free(rest);
    fm_gross_frei(l);
}

/* ---- Elementpruefung ------------------------------------------------------------ */

typedef struct { teil_t *t; const fm_cl_typ_t *l; } el_ctx_t;

static int el_ergebnis(void *ctx, size_t i, int ok, const fm_ch_art_t *arten, int n)
{
    el_ctx_t *c = ctx;
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "msno", c->l[i].msno);
    cJSON_AddStringToObject(o, "b", c->l[i].b);
    cJSON_AddStringToObject(o, "typ", c->l[i].typ);
    cJSON_AddNumberToObject(o, "ok", ok);
    cJSON *au = cJSON_AddObjectToObject(o, "ausgaenge");
    for (int k = 0; k < n; k++) cJSON_AddStringToObject(au, arten[k].name, arten[k].zahl ? "zahl" : "text");
    teil_add(c->t, o);
    return 0;
}

static void elementpruefung(const fm_ch_abruf_t *ab, long long now)
{
    size_t n;
    unsigned gen;
    fm_cl_typ_t *l = kopie(&s_pruef, &n, &gen);
    if (!l) return;
    fm_el_eintrag_t *e = heap_caps_calloc(n, sizeof *e, MALLOC_CAP_SPIRAM);
    unsigned char *rest = heap_caps_calloc(n, 1, MALLOC_CAP_SPIRAM);
    if (e && rest) {
        for (size_t i = 0; i < n; i++) { e[i].msno = l[i].msno; e[i].b = l[i].b; e[i].typ = l[i].typ; }
        teil_t t = { .feld = "ep", .max = TEIL_EP, .ts = now };
        el_ctx_t ec = { &t, l };
        int k = fm_el_abrufen(e, n, ab, pause_ms, NULL, el_ergebnis, &ec);
        teil_raus(&t);
        if (k >= 0) {
            for (size_t i = (size_t)k; i < n; i++) rest[i] = 1;
            behalten(&s_pruef, gen, rest);
        }
    }
    heap_caps_free(rest);
    heap_caps_free(e);
    fm_gross_frei(l);
}

/* ---- Charts ------------------------------------------------------------------------ */

typedef struct { teil_t *t; int msno; int n; } ch_ctx_t;

static int ch_wert(void *ctx, const char *b, const char *o, double v, const char *e)
{
    (void)e;   /* wie fm_chart.pl: ch ohne Einheit */
    ch_ctx_t *c = ctx;
    cJSON *w = cJSON_CreateObject();
    cJSON_AddNumberToObject(w, "msno", c->msno);
    cJSON_AddStringToObject(w, "b", b);
    cJSON_AddStringToObject(w, "o", o);
    cJSON_AddNumberToObject(w, "v", v);
    teil_add(c->t, w);
    c->n++;
    return 0;
}

static void charts(abruf_t *c, const fm_ch_abruf_t *ab, long long now)
{
    size_t n;
    unsigned gen;
    if (!fm_ch_faellig(s_next, s_next_gesetzt, now)) return;
    fm_cl_wert_t *l = kopie(&s_auswahl, &n, &gen);
    if (!l) return;
    fm_ch_ausw_t *a = heap_caps_calloc(n, sizeof *a, MALLOC_CAP_SPIRAM);
    if (!a) { fm_gross_frei(l); return; }
    teil_t t = { .feld = "ch", .max = TEIL_CH, .ts = now };
    int lesbar = 1;
    for (int m = 1; m <= FM_MS_MAX; m++) {
        if (!belegt(c, m)) continue;
        size_t k = 0;
        for (size_t i = 0; i < n; i++) if (l[i].msno == m) { a[k].b = l[i].b; a[k].o = l[i].o; k++; }
        if (!k) continue;
        ch_ctx_t cc = { &t, m, 0 };
        fm_ch_lauf_t erg;
        ms_stand_t *st = &s_stand[m - 1];
        if (fm_ch_werte_lesen(m, a, k, st->start, ab, ch_wert, &cc, &erg) != 0) continue;
        st->start = erg.naechster;
        if (!cc.n) lesbar = 0;
        if (erg.fehlt && !st->fehlt_gemeldet) {
            fm_agent_meldung("warn", "chart", 0, fm_m("ms", 2, fm_mz(m), fm_m("chart_nicht_lesbar", 1, fm_mz(erg.fehlt))));
            st->fehlt_gemeldet = 1;
        } else if (!erg.fehlt) {
            st->fehlt_gemeldet = 0;
        }
        if (!erg.vollstaendig && !st->budget_gemeldet) {
            fm_agent_meldung("warn", "chart", 0, fm_m("ms", 2, fm_mz(m), fm_m("chart_zeitbudget", 0)));
            st->budget_gemeldet = 1;
        } else if (erg.vollstaendig) {
            st->budget_gemeldet = 0;
        }
        ESP_LOGI(TAG, "Miniserver %d: %d Chart-Werte gelesen, %d nicht lesbar%s", m, cc.n, erg.fehlt, erg.vollstaendig ? "" : ", Zeitbudget erreicht");
    }
    teil_raus(&t);
    s_next = fm_ch_naechster(now, lesbar);
    s_next_gesetzt = 1;
    heap_caps_free(a);
    fm_gross_frei(l);
}

void fm_chart_schritt(long long now)
{
    if (!s_sperre) return;
    fm_ms_t *ms = heap_caps_calloc(FM_MS_MAX, sizeof *ms, MALLOC_CAP_SPIRAM);
    if (!ms) return;
    /* Auch ohne eingerichteten Miniserver: Anforderungen werden dann mit
     * v = null, Elementpruefungen mit ok = 0 beantwortet (wie fm_chart.pl),
     * sonst hingen sie bis zum Ablauf beim Server (Abschlusspruefung P3b) */
    int n = fm_ms_laden(ms);
    abruf_t c = { .ms = ms };
    fm_ch_abruf_t ab = { hole, &c, uhr, now + BUDGET };
    anforderungen(&c, &ab, now);
    elementpruefung(&ab, now);
    if (n > 0) charts(&c, &ab, now);
    if (c.hat_a) fm_http_frei(&c.a);
    fm_http_sitzung_ende(c.s);
    memset(ms, 0, FM_MS_MAX * sizeof *ms);   /* Zugangsdaten nicht laenger als noetig im RAM */
    heap_caps_free(ms);
    /* Stackreserve des Sammler-Tasks nach dem Schritt (Status, Abschlusspruefung P3b) */
    unsigned rest = (unsigned)uxTaskGetStackHighWaterMark(NULL);
    if (!s_stack_min || rest < s_stack_min) s_stack_min = rest;
    s_schritt_ts = now;
}

void fm_chart_status(cJSON *o)
{
    cJSON *c = cJSON_AddObjectToObject(o, "chart");
    cJSON_AddNumberToObject(c, "stack_min", s_stack_min);
    cJSON_AddNumberToObject(c, "schritt_ts", (double)s_schritt_ts);
}
