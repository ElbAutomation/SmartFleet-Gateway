/* Firmware-Update des Gateways (Spec 2026-10-06-geraete-updates, 3.3/3.4).
 *
 * Der Partner-Server erlaubt nur (desired.update) oder stoesst an (Auftrag
 * firmware_update). Liste und Image kommen von der Downloadquelle und werden
 * gegen den eingebauten Projekt-Schluessel geprueft - ein uebernommener
 * Partner-Server kann keine Firmware unterschieben. */
#include "fm_update.h"
#include "fm_agent.h"
#include "fm_gwindex.h"
#include "fm_b64.h"
#include "fm_sfw.h"
#include "fm_http.h"
#include "fm_net.h"
#include "fm_nvs.h"
#include "fm_rpc_geraet.h"
#include "fm_version.h"
#include "release_key.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "mbedtls/sha256.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if CONFIG_FM_DEV_OTA
#define INDEX_URL CONFIG_FM_UPDATE_INDEX_URL
#else
#define INDEX_URL "https://smartfleetmanager.de/downloads/gateway/index.txt"
#endif

#if CONFIG_FM_UPDATE_TESTSCHLUESSEL
#include "release_testkey.h"
#define PRUEFSCHLUESSEL FM_TEST_PUB
#else
#define PRUEFSCHLUESSEL FM_RELEASE_PUB
#endif

#define ERSTE_PRUEFUNG_S   300
#define PRUEFUNG_ALLE_S    86400
#define OHNE_SYNC_RUECKFALL_US (30LL * 60 * 1000000)
/* Obergrenze auch ohne Netz: eine neue Firmware mit kaputtem Netztreiber kaeme
 * sonst nie zurueck (Review P1b, Punkt 6). Lang genug fuer einen Netzausfall
 * beim Kunden. */
#define AUSSTEHEND_HOECHSTENS_US (12LL * 3600 * 1000000)
#define NEUSTART_SPAETESTENS_S 60
#define PAKET_STUECK 32768   /* Stueck von api/gwpaket.php (Antwort bis 64 KB) */

static const char *TAG = "fm_update";

static volatile int s_anforderung;       /* Auftrag liegt vor */
static char s_ziel[16];
static char s_letzte[16], s_ergebnis[48], s_verfuegbar[16];
static long long s_ts;
static volatile int s_ausstehend;        /* frisch installiert, noch nicht gut */
static int64_t s_netz_ohne_sync_us;      /* Netzzeit ohne Sync seit dem Start der neuen Firmware */
static volatile int s_neustart_bereit;   /* Image aktiviert, Neustart nach dem naechsten Sync */
static volatile int s_laeuft;            /* Sperre: Liste, Paket vor Ort oder vom Server in Arbeit */
static volatile int s_schreibt;          /* ein Image wird geschrieben - fuer die Anzeige */
static volatile size_t s_geladen, s_gesamt;
static volatile int s_suchen;            /* nur nachsehen (Button neben "Verfuegbar"), nichts installieren */
static long long s_geprueft;             /* letzter Abruf der Liste */
static char s_pruef_fehler[16];          /* "" oder liste_* des letzten Abrufs */
static char s_paket[33];                 /* Paket vom Server abholen (Fernwartung), 32 Hexzeichen */
static volatile int s_holt;              /* Paket wird gerade vom Server geholt (auch vor dem ersten Stueck) */

/* e ist ein Code (aktuell, neustart, installiert, zurueckgerollt, liste_*,
 * sonst der Grund aus laden()); die Einrichtungsseite uebersetzt ihn. */
static void ergebnis(const char *v, const char *e)
{
    snprintf(s_letzte, sizeof s_letzte, "%s", v ? v : "");
    snprintf(s_ergebnis, sizeof s_ergebnis, "%s", e);
    s_ts = (long long)time(NULL);
}

static int https(const char *url) { return !strncmp(url, "https://", 8); }

static int belegen(void) { return __atomic_exchange_n(&s_laeuft, 1, __ATOMIC_SEQ_CST) == 0; }
static void freigeben(void) { __atomic_store_n(&s_laeuft, 0, __ATOMIC_SEQ_CST); }

/* Ein Image in die freie Partition (Liste, Paket vor Ort, Paket vom Server).
 * SHA-256 und Laenge laufen mit; erst wenn beides zum signierten Eintrag
 * passt, wird die Partition aktiviert. roh (nur Entwicklungs-Builds): ohne
 * Eintrag und ohne Pruefung, wie das fruehere Entwicklungs-Update. */
typedef struct {
    esp_ota_handle_t h;
    const esp_partition_t *ziel;
    mbedtls_sha256_context sha;
    size_t gesamt;
    fm_gw_eintrag_t e;
    int roh, offen;
} schreiber_t;

static int schreiben_start(schreiber_t *w, const fm_gw_eintrag_t *e, const char **grund)
{
    memset(w, 0, sizeof *w);
    w->roh = e == NULL;
    if (e) w->e = *e;
    w->ziel = esp_ota_get_next_update_partition(NULL);
    if (!w->ziel) { *grund = "partition"; return -1; }
    if (esp_ota_begin(w->ziel, e ? e->groesse : OTA_SIZE_UNKNOWN, &w->h) != ESP_OK) { *grund = "flash"; return -1; }
    w->offen = 1;
    s_schreibt = 1;
    mbedtls_sha256_init(&w->sha);
    mbedtls_sha256_starts(&w->sha, 0);
    s_geladen = 0;
    s_gesamt = e ? e->groesse : 0;
    return 0;
}

static int schreiben(schreiber_t *w, const uint8_t *d, size_t n, const char **grund)
{
    if (!n) return 0;
    w->gesamt += n;
    if (!w->roh && w->gesamt > w->e.groesse) { *grund = "groesse"; return -1; }
    mbedtls_sha256_update(&w->sha, d, n);
    if (esp_ota_write(w->h, d, n) != ESP_OK) { *grund = "flash"; return -1; }
    s_geladen = w->gesamt;
    return 0;
}

static void schreiben_abbruch(schreiber_t *w)
{
    if (!w->offen) return;
    esp_ota_abort(w->h);
    mbedtls_sha256_free(&w->sha);
    w->offen = 0;
    s_schreibt = 0;
}

static int schreiben_ende(schreiber_t *w, const char **grund)
{
    uint8_t ist[32];
    mbedtls_sha256_finish(&w->sha, ist);
    if (!w->roh && w->gesamt != w->e.groesse) { *grund = "groesse"; schreiben_abbruch(w); return -1; }
    if (!w->roh && memcmp(ist, w->e.sha256, 32)) { *grund = "hash"; schreiben_abbruch(w); return -1; }
    mbedtls_sha256_free(&w->sha);
    w->offen = 0;
    s_schreibt = 0;
    if (esp_ota_end(w->h) != ESP_OK) { *grund = "image"; return -1; }   /* gibt den Handle in jedem Fall frei */
    if (esp_ota_set_boot_partition(w->ziel) != ESP_OK) { *grund = "bootpartition"; return -1; }
    return 0;
}

/* Grund eines Fehlschlags als Meldung: Code fw_upd_<grund>, sonst der Text */
static cJSON *grund_m(const char *g)
{
    char c[48];
    snprintf(c, sizeof c, "fw_upd_%s", g ? g : "");
    return fm_m_vorlage(c) ? fm_m(c, 0) : fm_mt(g);
}

/* Version merken: kommt die neue Firmware nicht bis zum Sync, erkennt die
 * alte nach dem Rueckfall, welche Version zurueckgerollt wurde. */
static void aktiviert(const char *v, int datei)
{
    fm_nvs_set_str("upd_neu", v);
    fm_agent_meldung("info", "agent_update", 0, fm_m(datei ? "fw_update_wird_installiert_datei" : "fw_update_wird_installiert", 1, fm_mt(v)));
    ergebnis(v, "neustart");
    s_neustart_bereit = 1;
}

static int laden(const fm_gw_eintrag_t *k, const char **grund)
{
    char url[200];
    const char *strich = strrchr(INDEX_URL, '/');
    snprintf(url, sizeof url, "%.*s%s", (int)(strich - INDEX_URL + 1), INDEX_URL, k->datei);
    schreiber_t w;
    if (schreiben_start(&w, k, grund) != 0) return -1;
    esp_http_client_config_t cfg = { .url = url, .timeout_ms = 15000, .buffer_size = 4096 };
    if (https(url)) cfg.crt_bundle_attach = esp_crt_bundle_attach;
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) { *grund = "speicher"; schreiben_abbruch(&w); return -1; }
    int rc = -1;
    *grund = "download";
    if (esp_http_client_open(c, 0) != ESP_OK || esp_http_client_fetch_headers(c) < 0
        || esp_http_client_get_status_code(c) != 200) goto ende;
    static uint8_t buf[4096];
    for (;;) {
        int n = esp_http_client_read(c, (char *)buf, sizeof buf);
        if (n < 0) { *grund = "download"; goto ende; }
        if (n == 0) break;
        if (schreiben(&w, buf, (size_t)n, grund) != 0) goto ende;
        esp_task_wdt_reset();
    }
    rc = schreiben_ende(&w, grund);
ende:
    schreiben_abbruch(&w);
    esp_http_client_cleanup(c);
    return rc;
}

/* Liste holen, Kandidat waehlen, bei Bedarf installieren. auftrag: per
 * Auftrag sofort; sonst nur mit update.auto im Fenster (darf). melden: ein
 * Fehler beim Abruf der Liste geht an den Server. 1, wenn die Liste da war. */
static int pruefen(int auftrag, int darf_auto, int melden)
{
    fm_http_antwort_t a;
    static fm_gw_eintrag_t e[16];
    size_t n = 0;
    esp_task_wdt_reset();
    int rc = fm_http_get(INDEX_URL, NULL, NULL, https(INDEX_URL), 32768, &a);
    esp_task_wdt_reset();
    int pr = (rc != 0 || a.status != 200) ? -3
           : a.abgeschnitten ? -4
           : fm_gwindex_parse(a.body, a.len, PRUEFSCHLUESSEL, CONFIG_IDF_TARGET, e, 16, &n);
    fm_http_frei(&a);
    s_geprueft = (long long)time(NULL);
    snprintf(s_pruef_fehler, sizeof s_pruef_fehler, "%s", pr == 0 ? "" : pr == -1 ? "liste_signatur" : pr == -2 ? "liste_form"
             : pr == -4 ? "liste_gross" : "liste_netz");
    if (pr != 0) {
        const char *g = pr == -1 ? "fw_liste_signatur" : pr == -2 ? "fw_liste_form"
                      : pr == -4 ? "fw_liste_gross" : "fw_liste_netz";
        ESP_LOGW(TAG, "%s", fm_m_vorlage(g));
        if (auftrag) ergebnis(NULL, pr == -1 ? "liste_signatur" : pr == -2 ? "liste_form" : pr == -4 ? "liste_gross" : "liste_netz");
        if (auftrag || melden) fm_agent_meldung("warn", "agent_update", 0, fm_m(g, 0));
        return 0;
    }
    char gesperrt[16] = "";
    fm_nvs_get_str("upd_fehl", gesperrt, sizeof gesperrt);
    const fm_gw_eintrag_t *k = fm_gwindex_wahl(e, n, CONFIG_IDF_TARGET, CONFIG_FM_FW_VERSION,
                                               auftrag, s_ziel, gesperrt[0] ? gesperrt : NULL);
    const fm_gw_eintrag_t *neueste = fm_gwindex_kandidat(e, n, CONFIG_IDF_TARGET, CONFIG_FM_FW_VERSION, NULL, NULL);
    snprintf(s_verfuegbar, sizeof s_verfuegbar, "%s", neueste ? neueste->v : "");
    if (!k) {
        if (auftrag) {
            ergebnis(NULL, "aktuell");
            fm_agent_meldung("info", "agent_update", 0, fm_m("fw_update_aktuell", 1, fm_mt(CONFIG_FM_FW_VERSION)));
        }
        return 1;
    }
    if (!auftrag && !darf_auto) return 1;
    ESP_LOGI(TAG, "Installiere Firmware %s", k->v);
    const char *grund = "";
    if (laden(k, &grund) != 0) {
        ESP_LOGW(TAG, "Firmware-Update auf %s gescheitert: %s", k->v, grund);
        ergebnis(k->v, grund);
        fm_agent_meldung("warn", "agent_update", 0, fm_m("fw_update_gescheitert", 2, fm_mt(k->v), grund_m(grund)));
        return 1;
    }
    aktiviert(k->v, 0);
    return 1;
}

/* ---------------- Paket .sfw (Spec 2026-10-11-esp32-p4b-fernwartung, 16) */

struct fm_update_paket {
    schreiber_t w;
    uint8_t kopf[FM_SFW_KOPF_MAX];
    size_t kl;
    int image;      /* Kopf geprueft, Image wird geschrieben */
    int gemeldet;
};

const char *fm_update_sperre(void)
{
    if (s_ausstehend) return "update_ausstehend";
    if (s_laeuft || s_neustart_bereit || s_anforderung || s_paket[0]) return "update_laeuft";
    return NULL;
}

static int abgelehnt(fm_update_paket_t *p, const char *grund)
{
    if (p->gemeldet) return -1;
    p->gemeldet = 1;
    ESP_LOGW(TAG, "Firmwarepaket abgelehnt: %s", grund);
    ergebnis(p->image && !p->w.roh ? p->w.e.v : NULL, grund);
    fm_agent_meldung("warn", "agent_update", 0, fm_m("fw_paket_abgelehnt", 1, grund_m(grund)));
    return -1;
}

fm_update_paket_t *fm_update_paket_neu(void)
{
    if (s_ausstehend || s_neustart_bereit || !belegen()) return NULL;
    fm_update_paket_t *p = heap_caps_calloc(1, sizeof *p, MALLOC_CAP_SPIRAM);
    if (!p) p = calloc(1, sizeof *p);
    if (!p) { freigeben(); return NULL; }
    s_geladen = s_gesamt = 0;
    return p;
}

int fm_update_paket_daten(fm_update_paket_t *p, const uint8_t *d, size_t n, const char **grund)
{
    if (p->image) return schreiben(&p->w, d, n, grund) ? abgelehnt(p, *grund) : 0;
    size_t nimm = n < sizeof p->kopf - p->kl ? n : sizeof p->kopf - p->kl;
    memcpy(p->kopf + p->kl, d, nimm);
    p->kl += nimm;
    size_t k = 0;
#if CONFIG_FM_DEV_OTA
    if (p->kopf[0] == 0xE9) {   /* rohes Image, nur Entwicklungs-Builds */
        if (schreiben_start(&p->w, NULL, grund)) return abgelehnt(p, *grund);
        p->image = 1;
    }
#endif
    if (!p->image) {
        fm_gw_eintrag_t e;
        int rc = fm_sfw_kopf(p->kopf, p->kl, PRUEFSCHLUESSEL, CONFIG_IDF_TARGET, &e, &k);
        if (rc == 1) return 0;
        if (rc) { *grund = rc == -1 ? "paket_signatur" : rc == -3 ? "paket_chip" : "paket_form"; return abgelehnt(p, *grund); }
        if (schreiben_start(&p->w, &e, grund)) return abgelehnt(p, *grund);
        p->image = 1;
        ESP_LOGI(TAG, "Firmwarepaket %s: Kopf gueltig, schreibe %u Byte", e.v, (unsigned)e.groesse);
    }
    if (schreiben(&p->w, p->kopf + k, p->kl - k, grund) || schreiben(&p->w, d + nimm, n - nimm, grund)) return abgelehnt(p, *grund);
    return 0;
}

int fm_update_paket_ende(fm_update_paket_t *p, const char **grund)
{
    if (!p->image) { *grund = "paket_form"; return abgelehnt(p, *grund); }
    if (schreiben_ende(&p->w, grund)) return abgelehnt(p, *grund);
    aktiviert(p->w.roh ? "dev" : p->w.e.v, 1);
    return 0;
}

void fm_update_paket_frei(fm_update_paket_t *p)
{
    if (!p) return;
    schreiben_abbruch(&p->w);
    free(p);
    freigeben();
}

int fm_update_suchen(void)
{
    if (s_schreibt || s_anforderung || s_paket[0] || s_neustart_bereit) return 0;
    s_suchen = 1;
    return 1;
}

int fm_update_paket_holen(const char *id)
{
    if (!id || strlen(id) != 32 || strspn(id, "0123456789abcdef") != 32 || fm_update_sperre()) return 0;
    snprintf(s_paket, sizeof s_paket, "%s", id);
    return 1;
}

/* Paket stueckweise ueber api/gwpaket.php (signierte POSTs wie das Backup);
 * geprueft wird es hier wie vor Ort. */
static void paket_holen(void)
{
    char id[33];
    snprintf(id, sizeof id, "%s", s_paket);
    const char *grund = "download";
    fm_update_paket_t *p = fm_update_paket_neu();
    if (!p) { s_paket[0] = 0; return; }
    s_holt = 1;
    s_paket[0] = 0;
    fm_agent_sitzung_t *srv = fm_agent_sitzung_neu();
    uint8_t *buf = heap_caps_malloc(PAKET_STUECK, MALLOC_CAP_SPIRAM);
    size_t ab = 0, groesse = 0;
    int ok = srv && buf;
    if (!ok) grund = "speicher";
    while (ok) {
        char body[96];
        snprintf(body, sizeof body, "{\"id\":\"%s\",\"ab\":%u}", id, (unsigned)ab);
        int st = 0;
        cJSON *a = NULL;
        esp_task_wdt_reset();
        int rc = fm_agent_sitzung_post(srv, "/api/gwpaket.php", body, strlen(body), &st, &a);
        const cJSON *b = cJSON_GetObjectItemCaseSensitive(a, "b64"), *g = cJSON_GetObjectItemCaseSensitive(a, "groesse"),
                    *v = cJSON_GetObjectItemCaseSensitive(a, "ab");
        size_t n = 0;
        if (rc != 0 || st != 200 || !cJSON_IsString(b) || !cJSON_IsNumber(g) || !cJSON_IsNumber(v) || (size_t)v->valuedouble != ab
            || g->valuedouble <= 0 || g->valuedouble > FM_GW_MAX_GROESSE + FM_SFW_KOPF_MAX
            || fm_b64u_decode(b->valuestring, buf, PAKET_STUECK, &n) || (!n && ab < (size_t)g->valuedouble)) {
            grund = "download";
            ok = 0;
        } else {
            groesse = (size_t)g->valuedouble;
            ok = fm_update_paket_daten(p, buf, n, &grund) == 0;
            ab += n;
        }
        cJSON_Delete(a);
        if (ok && ab >= groesse) break;
    }
    if (ok) fm_update_paket_ende(p, &grund);
    else abgelehnt(p, grund);
    free(buf);
    fm_agent_sitzung_ende(srv);
    fm_update_paket_frei(p);
    s_holt = 0;
}

static void update_task(void *arg)
{
    (void)arg;
    esp_task_wdt_add(NULL);
    int64_t naechste_us = esp_timer_get_time() + (int64_t)ERSTE_PRUEFUNG_S * 1000000;
    int64_t bereit_seit = 0, letzte_us = esp_timer_get_time();
    /* je Fenstertag ein automatischer Versuch; scheitert der Abruf der Liste,
     * jede Minute im Fenster erneut, gemeldet einmal je Fenstertag */
    long long auto_tag = -1, fehl_tag = -1;
    for (;;) {
        for (int i = 0; i < 60; i++) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_task_wdt_reset();
            if (s_anforderung || s_paket[0] || s_suchen) break;
        }
        int64_t jetzt = esp_timer_get_time();
        /* Rueckfall, wenn die neue Firmware mit Netz 30 min keinen Sync schafft */
        if (s_ausstehend && fm_net_hat_netz()) {
            s_netz_ohne_sync_us += jetzt - letzte_us;
            if (s_netz_ohne_sync_us > OHNE_SYNC_RUECKFALL_US) {
                ESP_LOGW(TAG, "Neue Firmware seit 30 min ohne Sync - Neustart, der Bootloader faellt zurueck");
                esp_restart();
            }
        }
        if (s_ausstehend && jetzt > AUSSTEHEND_HOECHSTENS_US) {
            ESP_LOGW(TAG, "Neue Firmware seit 12 h ohne Sync - Neustart, der Bootloader faellt zurueck");
            esp_restart();
        }
        letzte_us = jetzt;
        /* Image aktiviert: Neustart nach dem naechsten Sync (fm_update_sync_ok),
         * spaetestens nach 60 s, damit die Meldung beim Server ist */
        if (s_neustart_bereit) {
            if (!bereit_seit) bereit_seit = jetzt;
            if (jetzt - bereit_seit > (int64_t)NEUSTART_SPAETESTENS_S * 1000000) {
                fm_rpc_vor_neustart();
                esp_restart();
            }
            continue;
        }
        time_t t = time(NULL);
        if (t < 1700000000 || !fm_net_hat_netz()) {
            if (s_suchen) {   /* die Seite wartet auf ein Ergebnis */
                s_geprueft = (long long)t;
                snprintf(s_pruef_fehler, sizeof s_pruef_fehler, "liste_netz");
                s_suchen = 0;
            }
            continue;
        }
        if (s_paket[0]) { paket_holen(); continue; }
        /* Paket vor Ort laeuft: Auftrag und Automatik warten */
        if (!belegen()) continue;
        cJSON *des = fm_agent_desired_kopie();
        const cJSON *u = cJSON_GetObjectItemCaseSensitive(des, "update");
        const cJSON *f = cJSON_GetObjectItemCaseSensitive(u, "fenster_utc");
        int autom = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(u, "auto"));
        int im_fenster = 0;
        long long ftag = -1;
        if (autom && cJSON_GetArraySize(f) == 2) {
            const cJSON *von = cJSON_GetArrayItem(f, 0), *bis = cJSON_GetArrayItem(f, 1);
            if (cJSON_IsNumber(von) && cJSON_IsNumber(bis)) {
                im_fenster = fm_fenster_enthaelt(von->valueint, bis->valueint, (int)((t % 86400) / 60));
                ftag = fm_fenster_tag(von->valueint, bis->valueint, (long long)t);
            }
        }
        cJSON_Delete(des);
        if (s_anforderung) {
            pruefen(1, 0, 1);
            s_anforderung = 0;   /* erst danach: der Status zeigt "laeuft" auch waehrend des Abrufs der Liste */
            s_ziel[0] = 0;
        } else if (s_suchen) {
            pruefen(0, 0, 1);   /* nur nachsehen; ein Fehler beim Abruf geht an den Server */
            s_suchen = 0;
        } else if (im_fenster && auto_tag != ftag) {
            if (pruefen(0, 1, fehl_tag != ftag)) auto_tag = ftag;
            else fehl_tag = ftag;
        } else if (jetzt >= naechste_us) {
            pruefen(0, 0, 0);   /* nur nachsehen - fuer "verfuegbar" in der Anzeige */
            naechste_us = jetzt + (int64_t)(PRUEFUNG_ALLE_S + esp_random() % 3600) * 1000000;
        }
        freigeben();
    }
}

void fm_update_start(void)
{
    const esp_partition_t *laufend = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    if (laufend && esp_ota_get_state_partition(laufend, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        s_ausstehend = 1;
        ESP_LOGI(TAG, "Neue Firmware %s - gilt nach dem ersten erfolgreichen Sync als gut", CONFIG_FM_FW_VERSION);
    }
    char neu[16] = "";
    if (!s_ausstehend && esp_ota_get_last_invalid_partition() && fm_nvs_get_str("upd_neu", neu, sizeof neu) == 0 && neu[0]) {
        ESP_LOGW(TAG, "Firmware %s zurueckgerollt, %s laeuft wieder", neu, CONFIG_FM_FW_VERSION);
        fm_nvs_set_str("upd_fehl", neu);
        fm_nvs_set_str("upd_neu", "");
        ergebnis(neu, "zurueckgerollt");
        fm_agent_meldung("warn", "agent_update", 0, fm_m("fw_zurueckgerollt", 2, fm_mt(neu), fm_mt(CONFIG_FM_FW_VERSION)));
    }
    xTaskCreate(update_task, "fm_update", 10240, NULL, 4, NULL);
}

int fm_update_auftrag(const char *ziel, char *r, size_t cap)
{
    if (ziel && *ziel && (!fm_version_ok(ziel) || strlen(ziel) >= sizeof s_ziel)) {
        fm_jobs_meldung(r, cap, fm_m("job_fw_version_ungueltig", 0));
        return 0;
    }
    snprintf(s_ziel, sizeof s_ziel, "%s", ziel ? ziel : "");
    s_anforderung = 1;
    fm_jobs_meldung(r, cap, fm_m("job_fw_angenommen", 0));
    return 1;
}

int fm_update_ausstehend(void) { return s_ausstehend; }

void fm_update_sync_ok(void)
{
    if (s_ausstehend) {
        esp_ota_mark_app_valid_cancel_rollback();
        s_ausstehend = 0;
        fm_nvs_set_str("upd_neu", "");
        fm_nvs_set_str("upd_fehl", "");
        ergebnis(CONFIG_FM_FW_VERSION, "installiert");
        fm_agent_meldung("info", "agent_update", 0, fm_m("fw_installiert", 1, fm_mt(CONFIG_FM_FW_VERSION)));
    }
    if (s_neustart_bereit) {
        ESP_LOGI(TAG, "Meldung uebertragen - Neustart in die neue Firmware");
        fm_rpc_vor_neustart();
        vTaskDelay(pdMS_TO_TICKS(500));
        esp_restart();
    }
}

void fm_update_status(cJSON *o)
{
    cJSON *u = cJSON_AddObjectToObject(o, "update");
    cJSON_AddStringToObject(u, "letzte", s_letzte);
    cJSON_AddStringToObject(u, "ergebnis", s_ergebnis);
    cJSON_AddNumberToObject(u, "ts", (double)s_ts);
    cJSON_AddStringToObject(u, "verfuegbar", s_verfuegbar);
    cJSON_AddNumberToObject(u, "laeuft", s_schreibt || s_anforderung || s_paket[0] || s_holt ? 1 : 0);
    cJSON_AddNumberToObject(u, "geladen", (double)s_geladen);
    cJSON_AddNumberToObject(u, "gesamt", (double)s_gesamt);
    cJSON_AddNumberToObject(u, "ausstehend", s_ausstehend ? 1 : 0);
    cJSON_AddNumberToObject(u, "sucht", s_suchen ? 1 : 0);
    cJSON_AddNumberToObject(u, "geprueft", (double)s_geprueft);
    cJSON_AddStringToObject(u, "pruef_fehler", s_pruef_fehler);
}
