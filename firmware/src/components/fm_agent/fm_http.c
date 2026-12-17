#include "fm_waechter.h"
#include "fm_http.h"
#include "fm_wa.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char *TAG = "fm_http";

typedef struct {
    fm_http_antwort_t *a;
    size_t max, platz;
    /* Strom statt Puffer (fsget im Backup): Rumpf einer 200-Antwort an strom() */
    int (*strom)(void *arg, const uint8_t *p, size_t n);
    void *strom_arg;
    int strom_fehler;
    int64_t bis;          /* Gesamtfrist (esp_timer, us); 0 = keine (Stroeme) */
    int frist;            /* abgelaufen: Lesefrist auf 1 ms gesetzt */
} ctx_t;

/* Gesamtfrist je Anfrage (Review P1a): Jedes Datenstueck stellt den Watchdog
 * neu - eine tropfende Antwort hielte den Task sonst beliebig lange fest.
 * Grosszuegig, weil LoxAPP3.json ueber TLS laenger als 30 s dauern kann. */
#define GESAMT_US (180LL * 1000000)

/* Rumpfpuffer: ab 16 KB mit PSRAM nur dort (wie die cJSON-Knoten,
 * fm_sync.c) - ein wachsender LoxAPP3.json-Puffer darf nicht in den internen
 * RAM ausweichen. Scheitert die Anlage, bricht die Abfrage sauber ab. */
static void *speicher(size_t n)
{
    void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
    if (p || (n >= 16384 && heap_caps_get_total_size(MALLOC_CAP_SPIRAM))) return p;
    return malloc(n);
}

static esp_err_t ereignis(esp_http_client_event_t *e)
{
    ctx_t *c = e->user_data;
    if (e->event_id == HTTP_EVENT_ON_HEADER && e->header_key && e->header_value) {
        if (!strcasecmp(e->header_key, "X-FM-Sig")) {
            strncpy(c->a->sig, e->header_value, sizeof c->a->sig - 1);
        } else if (!strcasecmp(e->header_key, "Location")) {
            strncpy(c->a->location, e->header_value, sizeof c->a->location - 1);
        } else if (!strcasecmp(e->header_key, "Retry-After")) {
            strncpy(c->a->retry_after, e->header_value, sizeof c->a->retry_after - 1);
        }
    } else if (e->event_id == HTTP_EVENT_ON_DATA && e->data_len > 0 && c->strom) {
        if (esp_task_wdt_status(NULL) == ESP_OK) esp_task_wdt_reset();
        /* Nur den Rumpf einer 200-Antwort weiterreichen - eine Fehlerseite
         * waere sonst Dateiinhalt. Nach einem Fehler des Empfaengers
         * verwerfen (der Rueckgabewert des Handlers bricht nicht ab). */
        if (c->strom_fehler || esp_http_client_get_status_code(e->client) != 200) return ESP_OK;
        c->a->len += (size_t)e->data_len;
        if (c->strom(c->strom_arg, e->data, (size_t)e->data_len)) c->strom_fehler = 1;
    } else if (e->event_id == HTTP_EVENT_ON_DATA && e->data_len > 0 && c->bis && esp_timer_get_time() > c->bis) {
        /* Frist abgelaufen: nicht mehr auf Daten warten - die naechste leere
         * Leserunde bricht ab, ohne neue Verbindung (cancel_request baute eine auf) */
        if (!c->frist) { c->frist = 1; esp_http_client_set_timeout_ms(e->client, 1); }
    } else if (e->event_id == HTTP_EVENT_ON_DATA && e->data_len > 0) {
        /* Ein grosser Rumpf (LoxAPP3.json, Geraetebaum) dauert ueber TLS
         * laenger als der Task-Watchdog (30 s). Solange Daten kommen, lebt
         * der Task - nur fuer beim Watchdog angemeldete Tasks (Sync, Sammler),
         * sonst meldete esp_task_wdt_reset() einen Fehler. */
        if (esp_task_wdt_status(NULL) == ESP_OK) esp_task_wdt_reset();
        size_t n = (size_t)e->data_len;
        if (c->a->len + n > c->max) {
            c->a->abgeschnitten = 1;
            n = c->max > c->a->len ? c->max - c->a->len : 0;
        }
        if (n && c->a->len + n + 1 > c->platz) {
            size_t neu = c->platz ? c->platz * 2 : 2048;
            while (neu < c->a->len + n + 1) neu *= 2;
            if (neu > c->max + 1) neu = c->max + 1;
            char *b = speicher(neu);
            if (!b) return ESP_FAIL;
            if (c->a->body) {
                memcpy(b, c->a->body, c->a->len);
                free(c->a->body);
            }
            c->a->body = b;
            c->platz = neu;
        }
        if (n) {
            memcpy(c->a->body + c->a->len, e->data, n);
            c->a->len += n;
            c->a->body[c->a->len] = 0;
        }
    }
    return ESP_OK;
}

static int ausfuehren(esp_http_client_config_t *cfg, const char *body, size_t len,
                      const fm_sig_headers_t *h, size_t max, fm_http_antwort_t *a, const char *fern)
{
    memset(a, 0, sizeof *a);
    ctx_t c = { .a = a, .max = max, .bis = esp_timer_get_time() + GESAMT_US };
    cfg->event_handler = ereignis;
    cfg->user_data = &c;
    cfg->disable_auto_redirect = true;
    /* 401 nicht ohne Zugangsdaten wiederholen: der Client fragte sonst bis zur
     * Grenze erneut an und meldete einen Fehler statt der Antwort (Netzpruefung
     * zeigte beim Miniserver "keine Antwort") */
    cfg->max_authorization_retries = -1;
    cfg->timeout_ms = fern ? 30000 : 15000;
    cfg->buffer_size = 2048;
    cfg->buffer_size_tx = 1024;
    esp_http_client_handle_t cl = esp_http_client_init(cfg);
    if (!cl) return -1;
    if (body) {
        esp_http_client_set_method(cl, HTTP_METHOD_POST);
        esp_http_client_set_header(cl, "Content-Type", "application/json");
        esp_http_client_set_post_field(cl, body, (int)len);
    }
    if (h) {
        esp_http_client_set_header(cl, "X-FM-Site", h->site);
        esp_http_client_set_header(cl, "X-FM-Time", h->time);
        esp_http_client_set_header(cl, "X-FM-Nonce", h->nonce);
        esp_http_client_set_header(cl, "X-FM-Sig", h->sig);
    }
    if (fern) esp_http_client_set_header(cl, "X-FM-Fern", fern);
    esp_err_t e = esp_http_client_perform(cl);
    if (c.frist) {
        ESP_LOGW(TAG, "Anfrage nach %lld s abgebrochen (Gesamtfrist)", GESAMT_US / 1000000);
        e = ESP_FAIL;
    }
    a->status = fm_wa_status(e == ESP_OK, esp_http_client_get_status_code(cl));
    /* Verbindungswaechter: das Netz lebt - die eigene Seite ueber Loopback zaehlt nicht */
    if (a->status > 0 && !fern) fm_waechter_ok();
    esp_http_client_cleanup(cl);
    if (!a->body) {
        a->body = speicher(1);
        if (a->body) a->body[0] = 0;
    }
    return e == ESP_OK ? 0 : -1;
}

int fm_http_get(const char *url, const char *user, const char *pass, int tls_pruefen,
                size_t max, fm_http_antwort_t *a)
{
    esp_http_client_config_t cfg = { .url = url };
    if (user && *user) {
        cfg.username = user;
        cfg.password = pass ? pass : "";
        cfg.auth_type = HTTP_AUTH_TYPE_BASIC;
    }
    if (tls_pruefen) cfg.crt_bundle_attach = esp_crt_bundle_attach;
    else cfg.skip_cert_common_name_check = true;
    return ausfuehren(&cfg, NULL, 0, NULL, max, a, NULL);
}

int fm_http_post_json(const char *url, const char *body, size_t len, const fm_sig_headers_t *h,
                      int tls_pruefen, size_t max, fm_http_antwort_t *a)
{
    esp_http_client_config_t cfg = { .url = url };
    if (tls_pruefen) cfg.crt_bundle_attach = esp_crt_bundle_attach;
    else cfg.skip_cert_common_name_check = true;
    return ausfuehren(&cfg, body, len, h, max, a, NULL);
}

int fm_http_lokal(const char *methode, const char *pfad, const char *body, const char *token, size_t max,
                  fm_http_antwort_t *a)
{
    char url[96];
    snprintf(url, sizeof url, "http://127.0.0.1/api/%s", pfad);
    esp_http_client_config_t cfg = { .url = url };
    if (!strcmp(methode, "POST") && !body) body = "{}";
    if (strcmp(methode, "POST")) body = NULL;
    return ausfuehren(&cfg, body, body ? strlen(body) : 0, NULL, max, a, token);
}

struct fm_http_sitzung {
    esp_http_client_handle_t cl;
    ctx_t c;
    char basis[64];
};

fm_http_sitzung_t *fm_http_sitzung_neu(const char *basis, const char *user, const char *pass)
{
    fm_http_sitzung_t *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    snprintf(s->basis, sizeof s->basis, "%s", basis);
    char url[96];
    snprintf(url, sizeof url, "%s/", basis);
    esp_http_client_config_t cfg = {
        .url = url,
        .event_handler = ereignis,
        .user_data = &s->c,
        .disable_auto_redirect = true,
        .max_authorization_retries = -1,      /* siehe ausfuehren() */
        .timeout_ms = 15000,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
        .keep_alive_enable = true,
        .skip_cert_common_name_check = true,
    };
    if (user && *user) {
        cfg.username = user;
        cfg.password = pass ? pass : "";
        cfg.auth_type = HTTP_AUTH_TYPE_BASIC;
    }
    s->cl = esp_http_client_init(&cfg);
    if (!s->cl) {
        free(s);
        return NULL;
    }
    return s;
}

int fm_http_sitzung_strom(fm_http_sitzung_t *s, const char *pfad, int (*cb)(void *, const uint8_t *, size_t), void *arg,
                          fm_http_antwort_t *a)
{
    memset(a, 0, sizeof *a);
    if (!s) return -1;
    char url[1280];   /* prozentkodierte Pfade (fsget) */
    snprintf(url, sizeof url, "%s%s", s->basis, pfad);
    s->c = (ctx_t){ .a = a, .max = 0, .strom = cb, .strom_arg = arg };
    esp_http_client_set_url(s->cl, url);
    esp_err_t e = esp_http_client_perform(s->cl);
    a->status = fm_wa_status(e == ESP_OK, esp_http_client_get_status_code(s->cl));
    if (a->status > 0) fm_waechter_ok();   /* Verbindungswaechter: das Netz lebt */
    /* Nach einem Fehler (z. B. vom Miniserver geschlossene Keep-alive-
     * Verbindung) die Verbindung schliessen - sonst scheitern alle folgenden
     * Abrufe der Sitzung (Durchstich P2: 113 von 126 Dateien). */
    if (e != ESP_OK) esp_http_client_close(s->cl);
    int f = s->c.strom_fehler;
    s->c.strom = NULL;
    return (e == ESP_OK && !f) ? 0 : -1;
}

int fm_http_sitzung_get(fm_http_sitzung_t *s, const char *pfad, size_t max, fm_http_antwort_t *a)
{
    memset(a, 0, sizeof *a);
    if (!s) return -1;
    char url[1280];   /* prozentkodierte Pfade (fsget) */
    snprintf(url, sizeof url, "%s%s", s->basis, pfad);
    s->c = (ctx_t){ .a = a, .max = max };
    esp_http_client_set_url(s->cl, url);
    esp_err_t e = esp_http_client_perform(s->cl);
    a->status = fm_wa_status(e == ESP_OK, esp_http_client_get_status_code(s->cl));
    if (a->status > 0) fm_waechter_ok();   /* Verbindungswaechter: das Netz lebt */
    if (e != ESP_OK) esp_http_client_close(s->cl);   /* siehe fm_http_sitzung_strom */
    if (!a->body) {
        a->body = speicher(1);
        if (a->body) a->body[0] = 0;
    }
    return e == ESP_OK ? 0 : -1;
}

/* Gehaltene Verbindung zum Server fuer viele POSTs (Backup-Stuecke): eine
 * neue TLS-Verbindung je Stueck kostete den Handshake und kam auf 0,043 MB/s,
 * gehalten mit 1-MB-Stuecken auf 0,25 MB/s (Messung P2, Dach-Spec 15.3). */
struct fm_http_post_sitzung {
    esp_http_client_handle_t cl;
    ctx_t c;
};

fm_http_post_sitzung_t *fm_http_post_sitzung_neu(const char *url, int tls_pruefen)
{
    fm_http_post_sitzung_t *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    esp_http_client_config_t cfg = {
        .url = url,
        .event_handler = ereignis,
        .user_data = &s->c,
        .disable_auto_redirect = true,
        .timeout_ms = 30000,
        .buffer_size = 2048,
        .buffer_size_tx = 16384,
        .keep_alive_enable = true,
    };
    if (tls_pruefen) cfg.crt_bundle_attach = esp_crt_bundle_attach;
    else cfg.skip_cert_common_name_check = true;
    s->cl = esp_http_client_init(&cfg);
    if (!s->cl) {
        free(s);
        return NULL;
    }
    esp_http_client_set_method(s->cl, HTTP_METHOD_POST);
    esp_http_client_set_header(s->cl, "Content-Type", "application/json");
    return s;
}

int fm_http_post_sitzung_post(fm_http_post_sitzung_t *s, const char *url, const char *body, size_t len,
                              const fm_sig_headers_t *h, size_t max, fm_http_antwort_t *a)
{
    memset(a, 0, sizeof *a);
    if (!s) return -1;
    s->c = (ctx_t){ .a = a, .max = max };
    esp_http_client_set_url(s->cl, url);
    esp_http_client_set_post_field(s->cl, body, (int)len);
    if (h) {
        esp_http_client_set_header(s->cl, "X-FM-Site", h->site);
        esp_http_client_set_header(s->cl, "X-FM-Time", h->time);
        esp_http_client_set_header(s->cl, "X-FM-Nonce", h->nonce);
        esp_http_client_set_header(s->cl, "X-FM-Sig", h->sig);
    }
    esp_err_t e = esp_http_client_perform(s->cl);
    a->status = fm_wa_status(e == ESP_OK, esp_http_client_get_status_code(s->cl));
    if (a->status > 0) fm_waechter_ok();   /* Verbindungswaechter: das Netz lebt */
    if (e != ESP_OK) esp_http_client_close(s->cl);   /* naechster Versuch verbindet neu */
    if (!a->body) {
        a->body = speicher(1);
        if (a->body) a->body[0] = 0;
    }
    return e == ESP_OK ? 0 : -1;
}

void fm_http_post_sitzung_ende(fm_http_post_sitzung_t *s)
{
    if (!s) return;
    esp_http_client_cleanup(s->cl);
    free(s);
}

void fm_http_sitzung_trennen(fm_http_sitzung_t *s)
{
    if (s) esp_http_client_close(s->cl);
}

void fm_http_sitzung_ende(fm_http_sitzung_t *s)
{
    if (!s) return;
    esp_http_client_cleanup(s->cl);
    free(s);
}

void fm_http_frei(fm_http_antwort_t *a)
{
    if (!a) return;
    free(a->body);
    a->body = NULL;
    a->len = 0;
}
