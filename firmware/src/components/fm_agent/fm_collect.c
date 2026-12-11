/* Der Sammler - wie agent/bin/fm_collect.pl und FM::Collect::miniserver_record:
 * Katalogwerte je Miniserver (jeder Pfad je Lauf einmal), "fehlt"-Sperre 24 h
 * (nie fuer sys_cpu und Heap), rt_ms, Inventar nur bei geaenderter
 * LoxAPPversion3 (Sperre 1 h nach Fehlschlag), Geraetebaum gedrosselt (Gen 1
 * hoechstens stuendlich), Meldungen des Message Centers, Kennzahlen esp_*.
 * Ergebnis: ein Datensatz in den Spool. Laufzustand nur im RAM. */
#include "fm_agent.h"
#include "fm_catalog.h"
#include "fm_http.h"
#include "fm_kopplung.h"
#include "fm_ms.h"
#include "fm_net.h"
#include "fm_projekt.h"
#include "fm_chart_schritt.h"
#include "fm_nvs.h"
#include "fm_record.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sodium.h"
#include "sdkconfig.h"
#include "soc/soc_caps.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if SOC_TEMP_SENSOR_SUPPORTED
#include "driver/temperature_sensor.h"
#endif

static const char *TAG = "fm_collect";

#define FEHLT_PRUEFUNG   86400
#define IDENT_RETRY      3600
#define DEVTREE_GEN1_MIN 3600

typedef struct {
    char app_version[40];     /* LoxAPPversion3 der zuletzt erhobenen Identitaet */
    cJSON *ident;             /* {name, serial, mstype, firmware, project, controls, location, latitude, longitude} */
    long long ident_retry_at;
    long long devtree_next;
    char dm_uuid[64], mc_uuid[64];
    cJSON *rooms;             /* {uuid: name} */
    cJSON *seen;              /* gesehene Message-Center-Eintraege */
    cJSON *fehlt;             /* {key: bis} */
    int mstype;               /* -1 unbekannt */
    int erreichbar;           /* -1 noch nie gefragt */
} ms_cache_t;

static ms_cache_t s_c[FM_MS_MAX];
static long long s_next;

void fm_collect_status(cJSON *liste)
{
    for (int i = 0; i < FM_MS_MAX; i++) {
        if (s_c[i].erreichbar < 0) continue;
        cJSON *m = cJSON_CreateObject();
        cJSON_AddNumberToObject(m, "msno", i + 1);
        cJSON_AddBoolToObject(m, "erreichbar", s_c[i].erreichbar == 1);
        cJSON_AddItemToArray(liste, m);
    }
}

/* ---------------------------------------------------------------- Abrufe */

/* Sitzung zum Miniserver, der gerade gesammelt wird (lauf()): eine
 * TLS-Verbindung fuer alle Abfragen statt einer je Abfrage. */
static fm_http_sitzung_t *s_sitz;

static int abruf(const fm_ms_t *m, const char *pfad, size_t max, fm_http_antwort_t *a)
{
    esp_task_wdt_reset();
    int rc;
    if (s_sitz) {
        rc = fm_http_sitzung_get(s_sitz, pfad, max, a);
    } else {
        char basis[64], url[200];
        fm_ms_basis(m, basis, sizeof basis);
        snprintf(url, sizeof url, "%s%s", basis, pfad);
        rc = fm_http_get(url, m->user, m->pass, 0, max, a);
    }
    esp_task_wdt_reset();
    return rc;
}

typedef struct { char pfad[96]; int status; char *body; } antwort_t;

/* Katalogwerte - FM::Miniserver::collect */
static int werte(const fm_ms_t *m, ms_cache_t *c, const fm_metric_t **sel, size_t n, long long now,
                 cJSON *v, cJSON *neu_fehlt)
{
    antwort_t cache[32];   /* so viele wie fm_catalog_select() hoechstens liefert */
    size_t nc = 0;
    int antworten = 0;
    for (size_t i = 0; i < n; i++) {
        const fm_metric_t *mt = sel[i];
        const cJSON *bis = cJSON_GetObjectItemCaseSensitive(c->fehlt, mt->key);
        if (cJSON_IsNumber(bis) && bis->valuedouble > now) continue;
        char pfad[96];
        if (!strcmp(mt->path, "DEVICEMONITOR")) {
            if (!c->dm_uuid[0]) continue;
            snprintf(pfad, sizeof pfad, "/jdev/sps/io/%s/all", c->dm_uuid);
        } else {
            snprintf(pfad, sizeof pfad, "%s", mt->path);
        }
        antwort_t *an = NULL;
        for (size_t k = 0; k < nc; k++) if (!strcmp(cache[k].pfad, pfad)) { an = &cache[k]; break; }
        if (!an && nc < sizeof cache / sizeof *cache) {
            fm_http_antwort_t a;
            abruf(m, pfad, 8192, &a);
            an = &cache[nc++];
            snprintf(an->pfad, sizeof an->pfad, "%s", pfad);
            an->status = a.status;
            an->body = a.body;                 /* uebernommen, unten freigegeben */
            if (a.status == 200) antworten++;
        }
        if (!an) continue;
        if (an->status != 200) {
            if (an->status == 404 || an->status == 400) cJSON_AddItemToArray(neu_fehlt, cJSON_CreateString(mt->key));
            continue;
        }
        double wert;
        char ll[64];
        int roh = !strcmp(mt->pick, "tempcpu") || !strcmp(mt->pick, "tempstm32");
        int ok = roh ? fm_parse_value(mt->pick, an->body, &wert)
                     : (fm_ll_value(an->body, ll, sizeof ll) && fm_parse_value(mt->pick, ll, &wert));
        if (ok) cJSON_AddNumberToObject(v, mt->key, wert);
        else cJSON_AddItemToArray(neu_fehlt, cJSON_CreateString(mt->key));
    }
    for (size_t k = 0; k < nc; k++) free(cache[k].body);
    return antworten > 0;
}

static void fehlt_merken(ms_cache_t *c, const cJSON *v, const cJSON *neu, long long now)
{
    if (!c->fehlt) c->fehlt = cJSON_CreateObject();
    const cJSON *x;
    cJSON_ArrayForEach(x, v) cJSON_DeleteItemFromObjectCaseSensitive(c->fehlt, x->string);
    cJSON_ArrayForEach(x, neu) {
        const char *k = x->valuestring;
        if (!strcmp(k, "sys_cpu") || !strcmp(k, "sys_heap_used") || !strcmp(k, "sys_heap_total")) continue;  /* nie merken */
        cJSON_DeleteItemFromObjectCaseSensitive(c->fehlt, k);
        cJSON_AddNumberToObject(c->fehlt, k, (double)(now + FEHLT_PRUEFUNG));
    }
    /* abgelaufene Eintraege, die nicht erneut fehlten, gehen raus */
    for (cJSON *e = c->fehlt->child, *nx; e; e = nx) {
        nx = e->next;
        if (cJSON_IsNumber(e) && e->valuedouble <= now) cJSON_Delete(cJSON_DetachItemViaPointer(c->fehlt, e));
    }
}

static const char *txt(const cJSON *o, const char *k)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

static int vergleich(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

/* Identitaet aus LoxAPP3.json - FM::Miniserver::identity */
static void identitaet(const fm_ms_t *m, ms_cache_t *c, const char *app_version, long long now)
{
    fm_http_antwort_t a;
    abruf(m, "/data/LoxAPP3.json", 3 * 1024 * 1024, &a);
    cJSON *d = (a.status == 200 && !a.abgeschnitten) ? cJSON_ParseWithLength(a.body, a.len) : NULL;
    fm_http_frei(&a);
    const cJSON *i = cJSON_GetObjectItemCaseSensitive(d, "msInfo");
    if (!cJSON_IsObject(i)) {
        cJSON_Delete(d);
        c->ident_retry_at = now + IDENT_RETRY;
        ESP_LOGW(TAG, "Inventar nicht lesbar - neuer Versuch in einer Stunde");
        return;
    }
    char fw[40] = "";
    abruf(m, "/jdev/cfg/version", 4096, &a);
    if (a.status == 200) fm_ll_value(a.body, fw, sizeof fw);
    fm_http_frei(&a);
    cJSON *id = cJSON_CreateObject();
    const char *s;
    const cJSON *n;
    cJSON_AddItemToObject(id, "name", (s = txt(i, "msName")) ? cJSON_CreateString(s) : cJSON_CreateNull());
    cJSON_AddItemToObject(id, "serial", (s = txt(i, "serialNr")) ? cJSON_CreateString(s) : cJSON_CreateNull());
    n = cJSON_GetObjectItemCaseSensitive(i, "miniserverType");
    cJSON_AddItemToObject(id, "mstype", cJSON_IsNumber(n) ? cJSON_CreateNumber(n->valuedouble) : cJSON_CreateNull());
    c->mstype = cJSON_IsNumber(n) ? n->valueint : -1;
    cJSON_AddItemToObject(id, "firmware", fw[0] ? cJSON_CreateString(fw) : cJSON_CreateNull());
    cJSON_AddItemToObject(id, "project", (s = txt(i, "projectName")) ? cJSON_CreateString(s) : cJSON_CreateNull());
    const cJSON *ctl = cJSON_GetObjectItemCaseSensitive(d, "controls");
    cJSON_AddNumberToObject(id, "controls", cJSON_IsObject(ctl) ? cJSON_GetArraySize(ctl) : 0);
    cJSON_AddItemToObject(id, "location", (s = txt(i, "location")) ? cJSON_CreateString(s) : cJSON_CreateNull());
    static const char *koord[] = { "latitude", "longitude" };
    for (int k = 0; k < 2; k++) {
        n = cJSON_GetObjectItemCaseSensitive(i, koord[k]);
        cJSON_AddItemToObject(id, koord[k], n ? cJSON_Duplicate(n, 1) : cJSON_CreateNull());
    }
    snprintf(c->dm_uuid, sizeof c->dm_uuid, "%s", (s = txt(i, "deviceMonitor")) ? s : "");
    /* Message Center: erster Schluessel nach Sortierung, wie (sort keys ...)[0] */
    c->mc_uuid[0] = 0;
    const cJSON *mc = cJSON_GetObjectItemCaseSensitive(d, "messageCenter");
    int nm = cJSON_IsObject(mc) ? cJSON_GetArraySize(mc) : 0;
    if (nm > 0) {
        const char **keys = malloc((size_t)nm * sizeof *keys);
        int k = 0;
        const cJSON *x;
        if (keys) {
            cJSON_ArrayForEach(x, mc) if (x->string) keys[k++] = x->string;
            qsort(keys, (size_t)k, sizeof *keys, vergleich);
            if (k) snprintf(c->mc_uuid, sizeof c->mc_uuid, "%s", keys[0]);
            free(keys);
        }
    }
    cJSON_Delete(c->rooms);
    c->rooms = cJSON_CreateObject();
    const cJSON *rooms = cJSON_GetObjectItemCaseSensitive(d, "rooms"), *r;
    if (!cJSON_IsObject(rooms)) rooms = NULL;
    cJSON_ArrayForEach(r, rooms) {
        const char *rn = txt(r, "name");
        if (r->string && rn) cJSON_AddStringToObject(c->rooms, r->string, rn);
    }
    cJSON_Delete(d);
    cJSON_Delete(c->ident);
    c->ident = id;
    snprintf(c->app_version, sizeof c->app_version, "%s", app_version);
    c->ident_retry_at = 0;
    ESP_LOGI(TAG, "Inventar erhoben (LoxAPPversion3 %s)", app_version);
}

/* Meldungen des Message Centers - fm_collect.pl, FM::Miniserver::messages */
static void meldungen(const fm_ms_t *m, ms_cache_t *c, int msno)
{
    if (!c->mc_uuid[0]) return;
    char pfad[128];
    snprintf(pfad, sizeof pfad, "/jdev/sps/io/%s/getEntries/2", c->mc_uuid);
    fm_http_antwort_t a;
    abruf(m, pfad, 256 * 1024, &a);
    cJSON *aussen = a.status == 200 ? cJSON_ParseWithLength(a.body, a.len) : NULL;
    fm_http_frei(&a);
    const cJSON *ll = cJSON_GetObjectItemCaseSensitive(aussen, "LL");
    const char *wert = txt(ll, "value");
    cJSON *innen = wert && *wert ? cJSON_Parse(wert) : NULL;
    cJSON_Delete(aussen);
    const cJSON *eintraege = cJSON_GetObjectItemCaseSensitive(innen, "entries");
    if (!cJSON_IsArray(eintraege)) { cJSON_Delete(innen); return; }
    cJSON *offen = cJSON_CreateArray();
    const cJSON *e;
    cJSON_ArrayForEach(e, eintraege) if (!cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(e, "isHistoric"))) cJSON_AddItemToArray(offen, cJSON_Duplicate(e, 1));
    cJSON_Delete(innen);
    cJSON *neu = NULL;
    cJSON *ev = fm_ms_message_events(offen, c->seen, c->rooms, &neu);
    cJSON_Delete(offen);
    cJSON_Delete(c->seen);
    c->seen = neu;
    cJSON_ArrayForEach(e, ev) fm_agent_melden(txt(e, "sev"), txt(e, "src"), txt(e, "msg"), msno, txt(e, "room"), txt(e, "detail"));
    cJSON_Delete(ev);
}

/* ------------------------------------------------------------ Kennzahlen */

static cJSON *esp_kennzahlen(void)
{
    cJSON *lb = cJSON_CreateObject();
    cJSON_AddNumberToObject(lb, "esp_heap_free", (double)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(lb, "esp_heap_min", (double)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(lb, "esp_heap_total", (double)heap_caps_get_total_size(MALLOC_CAP_INTERNAL));
    size_t psram = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    if (psram) {
        cJSON_AddNumberToObject(lb, "esp_psram_free", (double)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        cJSON_AddNumberToObject(lb, "esp_psram_total", (double)psram);
    }
    cJSON_AddNumberToObject(lb, "esp_uptime", (double)(esp_timer_get_time() / 1000000));
    cJSON_AddNumberToObject(lb, "esp_reset_reason", (double)esp_reset_reason());
    int rssi;
    if (fm_net_rssi(&rssi) == 0) cJSON_AddNumberToObject(lb, "esp_rssi", rssi);
    cJSON_AddNumberToObject(lb, "esp_lan", fm_net_ist_wlan() ? 0 : 1);   /* Partner-UI: Netzkachel statt WLAN-Signal */
#if SOC_TEMP_SENSOR_SUPPORTED
    static temperature_sensor_handle_t ts;
    if (!ts) {
        temperature_sensor_config_t tc = TEMPERATURE_SENSOR_CONFIG_DEFAULT(10, 80);
        if (temperature_sensor_install(&tc, &ts) == ESP_OK) temperature_sensor_enable(ts);
        else ts = NULL;
    }
    float grad;
    if (ts && temperature_sensor_get_celsius(ts, &grad) == ESP_OK) cJSON_AddNumberToObject(lb, "esp_temp", round(grad * 10.0) / 10.0);
#endif
    return lb;
}

/* ------------------------------------------------------------------ Lauf */

static void lauf(long long now, int interval, const cJSON *tcfg)
{
    const fm_metric_t *sel[32];
    size_t n = fm_catalog_select(cJSON_GetObjectItemCaseSensitive(tcfg, "miniserver"), sel, 32);
    const cJSON *inv = cJSON_GetObjectItemCaseSensitive(tcfg, "inventory");
    const cJSON *dt = cJSON_GetObjectItemCaseSensitive(tcfg, "devicetree");
    const cJSON *dte = cJSON_GetObjectItemCaseSensitive(tcfg, "devicetree_every");
    int will_inventar = !(inv && !cJSON_IsTrue(inv) && !(cJSON_IsNumber(inv) && inv->valuedouble));
    int will_baum = !(dt && !cJSON_IsTrue(dt) && !(cJSON_IsNumber(dt) && dt->valuedouble));
    int every = (cJSON_IsNumber(dte) && dte->valueint >= 1) ? dte->valueint : 3;

    /* statisch statt auf dem Stack: 8 x gut 200 Byte, und darunter laeuft
     * noch der TLS-Handshake mit dem Miniserver */
    static fm_ms_t ms[FM_MS_MAX];
    fm_ms_laden(ms);
    if (!n && !will_inventar) for (int i = 0; i < FM_MS_MAX; i++) ms[i].belegt = 0;
    cJSON *liste = cJSON_CreateArray();
    for (int i = 0; i < FM_MS_MAX; i++) {
        if (!ms[i].belegt) { s_c[i].erreichbar = -1; continue; }
        ms_cache_t *c = &s_c[i];
        char basis[64];
        fm_ms_basis(&ms[i], basis, sizeof basis);
        s_sitz = fm_http_sitzung_neu(basis, ms[i].user, ms[i].pass);
        cJSON *rec = cJSON_CreateObject();
        cJSON_AddNumberToObject(rec, "msno", i + 1);
        cJSON *v = cJSON_CreateObject(), *neu = cJSON_CreateArray();
        int64_t t0 = esp_timer_get_time();
        int ok = n ? werte(&ms[i], c, sel, n, now, v, neu) : -1;
        if (n) cJSON_AddNumberToObject(rec, "rt_ms", (double)((esp_timer_get_time() - t0) / 1000));
        fehlt_merken(c, v, neu, now);
        cJSON_Delete(neu);
        cJSON_AddItemToObject(rec, "v", v);
        if (will_inventar) {
            fm_http_antwort_t a;
            char appv[40] = "";
            abruf(&ms[i], "/jdev/sps/LoxAPPversion3", 4096, &a);
            if (a.status == 200) fm_ll_value(a.body, appv, sizeof appv);
            if (ok < 0) ok = a.status == 200;
            fm_http_frei(&a);
            int gesperrt = c->ident_retry_at > now && c->ident_retry_at <= now + IDENT_RETRY * 5;
            if (appv[0] && !gesperrt && (!c->ident || strcmp(c->app_version, appv))) identitaet(&ms[i], c, appv, now);
            if (appv[0]) fm_projekt_version(i + 1, appv);   /* Projektdatei bei neuer Programmversion (Spec P3a, 3.1) */
        }
        /* Geraetebaum gedrosselt; Gen 1 und Go Gen 1 hoechstens stuendlich */
        int e = every;
        if (c->mstype == 0 || c->mstype == 1) {
            int min_e = (DEVTREE_GEN1_MIN + interval - 1) / interval;
            if (e < min_e) e = min_e;
        }
        if (will_baum && (c->devtree_next <= now || c->devtree_next > now + (long long)interval * e * 5)) {
            c->devtree_next = now + (long long)interval * e;
            fm_http_antwort_t a;
            abruf(&ms[i], "/data/status", 512 * 1024, &a);
            if (a.status != 200) { fm_http_frei(&a); abruf(&ms[i], "/status", 512 * 1024, &a); }
            cJSON *baum = a.status == 200 ? fm_status_xml_parse(a.body, a.len) : NULL;
            fm_http_frei(&a);
            if (baum) cJSON_AddItemToObject(rec, "devtree", baum);
        }
        c->erreichbar = ok > 0 ? 1 : 0;
        cJSON_AddNumberToObject(rec, "reachable", c->erreichbar);
        cJSON *id = c->ident ? cJSON_Duplicate(c->ident, 1) : cJSON_CreateObject();
        cJSON_AddItemToObject(rec, "ident", id);
        cJSON_AddItemToArray(liste, rec);
        meldungen(&ms[i], c, i + 1);
        fm_http_sitzung_ende(s_sitz);
        s_sitz = NULL;
    }
    sodium_memzero(ms, sizeof ms);

    char name[64] = "", idtxt[20];
    if (fm_nvs_get_str("geraet", name, sizeof name) != 0 || !name[0]) snprintf(name, sizeof name, "%s", fm_net_mdns_name());
    uint8_t mac[6];
    esp_efuse_mac_get_default(mac);
    snprintf(idtxt, sizeof idtxt, "esp-%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    cJSON *rec = fm_record_build(now, esp_kennzahlen(), liste, name, CONFIG_FM_FW_VERSION, idtxt);
    /* Chip fuer die Wahl in der Versionsliste der Firmware (Spec 2026-10-06, 2.5) */
    cJSON_AddStringToObject(rec, "lb_chip", CONFIG_IDF_TARGET);
    fm_agent_spool_anhaengen(rec);
    cJSON_Delete(rec);
    ESP_LOGI(TAG, "Sammellauf fertig, Stackreserve %u Byte", (unsigned)uxTaskGetStackHighWaterMark(NULL));
}

void fm_collect_task(void *arg)
{
    (void)arg;
    for (int i = 0; i < FM_MS_MAX; i++) { s_c[i].mstype = -1; s_c[i].erreichbar = -1; }
    esp_task_wdt_add(NULL);
    /* Erster Lauf nicht sofort: Stuerzt das Sammeln ab, startet das Geraet neu
     * und saesse sonst in einer Schleife, ohne dass die Einrichtungsseite je
     * erreichbar waere. Nach einem Absturz laenger warten, damit sich die
     * Einstellung (z. B. ein Miniserver) dort aendern laesst. */
    esp_reset_reason_t grund = esp_reset_reason();
    int absturz = grund == ESP_RST_PANIC || grund == ESP_RST_TASK_WDT || grund == ESP_RST_INT_WDT || grund == ESP_RST_WDT;
    int warten = absturz ? 600 : 60;
    if (absturz) ESP_LOGW(TAG, "Letzter Start nach einem Absturz - erster Sammellauf in %d s", warten);
    for (int i = 0; i < warten; i++) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        esp_task_wdt_reset();
    }
    long long chart_next = 0;
    for (;;) {
        esp_task_wdt_reset();
        long long now = (long long)time(NULL);
        if (fm_gekoppelt() && fm_net_hat_netz() && now > 1700000000) {
            cJSON *des = fm_agent_desired_kopie();
            const cJSON *tcfg = cJSON_GetObjectItemCaseSensitive(des, "telemetry");
            const cJSON *iv = cJSON_GetObjectItemCaseSensitive(tcfg, "interval");
            int interval = (cJSON_IsNumber(iv) && iv->valueint >= 60) ? iv->valueint : 300;
            if (!s_next || s_next <= now || s_next > now + (long long)interval * 5) {
                s_next = now + interval;
                lauf(now, interval, tcfg);
            }
            cJSON_Delete(des);
            /* Charts, Systemwerte, Elementpruefung im Minutentakt (Spec P3b, 2) -
             * im selben Task, also nie gleichzeitig mit der Telemetrie */
            now = (long long)time(NULL);
            if (!chart_next || chart_next <= now || chart_next > now + 300) {
                chart_next = now + 60;
                fm_chart_schritt(now);
            }
        }
        for (int i = 0; i < 10; i++) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_task_wdt_reset();
        }
    }
}
