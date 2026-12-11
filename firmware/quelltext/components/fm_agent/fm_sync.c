/* Sync im Minutentakt - wie agent/bin/fm_sync.pl:
 * Rumpf {v, seq, ts, ack, samples, events}, signiert (Pfad mit Praefix der
 * Basis-URL). Die Antwort zaehlt nur bei HTTP 200 UND gueltiger X-FM-Sig UND
 * lesbarem JSON - sonst bleiben Spool, Meldungen und Quittungen liegen und gehen
 * beim naechsten Mal mit. "Verbunden" heisst durchgekommen. */
#include "fm_agent.h"
#include "fm_events.h"
#include "fm_http.h"
#include "fm_jobs.h"
#include "fm_kopplung.h"
#include "fm_net.h"
#include "fm_sig.h"
#include "fm_spool.h"
#include "fm_update.h"
#include "fm_backup.h"
#include "fm_projekt.h"
#include "fm_gross.h"
#include "fm_chart_schritt.h"
#include "fm_waechter.h"
#include "fm_netprobe.h"
#include "fm_tresor_geraet.h"
#include "fm_rpc_geraet.h"
#include "fm_selftest.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#if CONFIG_HEAP_USE_HOOKS
#include "esp_debug_helpers.h"
#include "esp_cpu_utils.h"
#endif
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sodium.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *TAG = "fm_sync";
static volatile unsigned s_stack_min;   /* kleinste Stackreserve des Sync-Tasks seit dem Start, Byte */

static fm_spool_t *s_spool;
static fm_events_t *s_events;
static SemaphoreHandle_t s_lock;
static cJSON *s_desired, *s_acks;
/* Fehlgeschlagene Speicheranforderungen (Diagnose des internen RAM, 2026-10-09):
 * Anzahl, groesste Anforderung und deren Faehigkeiten, unter /api/status */
static volatile uint32_t s_alloc_fehl, s_alloc_groesst, s_alloc_caps;
static const char *volatile s_alloc_fn;   /* Funktion des groessten Fehlversuchs (Konstante aus ESP-IDF) */

#if CONFIG_HEAP_USE_HOOKS
/* Nur Entwicklungs-Builds (sdkconfig.dev): Wer drueckt den internen RAM auf
 * seinen Tiefpunkt? Bei jedem neuen Tiefpunkt unter 8 KB Task und Groesse der
 * Anforderung, die letzten sechs (Befund 2026-10-16: 64 Byte im Backup).
 * Laeuft bei jeder Anforderung: keine Sperre, kein Log, nicht im ISR. */
typedef struct { uint32_t frei, groesse; char task[12]; uint32_t pc[8]; } tief_t;
static tief_t s_tief[6];
static volatile uint32_t s_tief_n, s_tief_min = UINT32_MAX;

void esp_heap_trace_alloc_hook(void *ptr, size_t size, uint32_t caps)
{
    (void)caps;
    if (!ptr || xPortInIsrContext() || !esp_ptr_internal(ptr)) return;
    size_t frei = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    if (frei >= 8192 || frei >= s_tief_min) return;
    s_tief_min = (uint32_t)frei;
    tief_t *t = &s_tief[s_tief_n++ % 6];
    t->frei = (uint32_t)frei;
    t->groesse = (uint32_t)size;
    const char *n = pcTaskGetName(NULL);
    size_t i = 0;
    for (; n && n[i] && i < sizeof t->task - 1; i++) t->task[i] = n[i];
    t->task[i] = 0;
    /* Aufrufer: Backtrace wie in der Absturz-Aufzeichnung, aufzuloesen mit addr2line */
    esp_backtrace_frame_t fr;
    esp_backtrace_get_start(&fr.pc, &fr.sp, &fr.next_pc);
    for (i = 0; i < 8; i++) t->pc[i] = 0;
    for (i = 0; i < 8 && fr.next_pc && esp_backtrace_get_next_frame(&fr); i++) t->pc[i] = esp_cpu_process_stack_pc(fr.pc);
}
#endif

static long long s_seq;
static long long s_selftest_last;   /* letzter Selbsttest der Ablage, nur im RAM: nach dem Start gleich wieder */
static volatile long long s_ok_at;
static char s_fehler[48];

#define SPERREN()   xSemaphoreTake(s_lock, portMAX_DELAY)
#define FREIGEBEN() xSemaphoreGive(s_lock)

/* Mit PSRAM nur dort, ohne Rueckfall: ein grosses LoxAPP3.json saugte sonst
 * bei vollem PSRAM den internen RAM leer, in dem WLAN und mbedTLS arbeiten
 * (Review W5). Lieber "Inventar nicht lesbar" als ein Absturz. */
static void *psram_malloc(size_t n)
{
    if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM)) return heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
    return malloc(n);
}

static void *psram_calloc(size_t n)
{
    void *p = psram_malloc(n);
    if (p) memset(p, 0, n);
    return p;
}

cJSON *fm_agent_desired_kopie(void)
{
    SPERREN();
    cJSON *c = s_desired ? cJSON_Duplicate(s_desired, 1) : cJSON_CreateObject();
    FREIGEBEN();
    return c;
}

void fm_agent_spool_anhaengen(const cJSON *rec)
{
    SPERREN();
    fm_spool_append(s_spool, rec);
    FREIGEBEN();
}

void fm_agent_melden(const char *sev, const char *src, const char *msg, int msno, const char *room, const char *detail)
{
    SPERREN();
    fm_events_add(s_events, (long long)time(NULL), sev, src, msg, msno, room, detail);
    FREIGEBEN();
}

void fm_agent_meldung(const char *sev, const char *src, int msno, cJSON *m)
{
    fm_agent_meldung_d(sev, src, msno, m, NULL);
}

void fm_agent_meldung_d(const char *sev, const char *src, int msno, cJSON *m, const char *detail)
{
    SPERREN();
    fm_events_add_md(s_events, (long long)time(NULL), sev, src, msno, m, detail);
    FREIGEBEN();
    cJSON_Delete(m);
}

void fm_agent_status(cJSON *o)
{
    long long now = (long long)time(NULL);
    cJSON *s = cJSON_AddObjectToObject(o, "sync");
    if (s_ok_at) cJSON_AddNumberToObject(s, "ok_vor_s", (double)(now - s_ok_at));
    if (s_fehler[0]) cJSON_AddStringToObject(s, "fehler", s_fehler);
    SPERREN();
    cJSON_AddNumberToObject(s, "spool", (double)fm_spool_count(s_spool));
    cJSON_AddNumberToObject(s, "meldungen", (double)fm_events_count(s_events));
    FREIGEBEN();
    cJSON_AddNumberToObject(s, "stack_min", s_stack_min);
    fm_collect_status(cJSON_AddArrayToObject(o, "ms_status"));
    fm_update_status(o);
    fm_backup_status(o);
    fm_projekt_status(o);
    fm_chart_status(o);
    fm_waechter_status(o);
    fm_netprobe_status(o);
    fm_tresor_status(o);
    cJSON *sp = cJSON_AddObjectToObject(o, "speicher");
    cJSON_AddNumberToObject(sp, "intern_min", (double)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(sp, "intern_frei", (double)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(sp, "fehlversuche", s_alloc_fehl);
    cJSON_AddNumberToObject(sp, "groesster_fehlversuch", s_alloc_groesst);
    cJSON_AddNumberToObject(sp, "caps", s_alloc_caps);
    if (s_alloc_fn) cJSON_AddStringToObject(sp, "funktion", s_alloc_fn);
#if CONFIG_HEAP_USE_HOOKS
    cJSON *tl = cJSON_AddArrayToObject(sp, "tiefpunkte");
    for (uint32_t i = 0; i < 6 && i < s_tief_n; i++) {
        const tief_t *t = &s_tief[(s_tief_n - 1 - i) % 6];
        cJSON *x = cJSON_CreateObject();
        cJSON_AddNumberToObject(x, "frei", t->frei);
        cJSON_AddNumberToObject(x, "groesse", t->groesse);
        cJSON_AddStringToObject(x, "task", t->task);
        char bt[8 * 11 + 1] = "";
        for (int k = 0; k < 8 && t->pc[k]; k++) snprintf(bt + strlen(bt), sizeof bt - strlen(bt), "%s0x%08x", k ? " " : "", (unsigned)t->pc[k]);
        cJSON_AddStringToObject(x, "bt", bt);
        cJSON_AddItemToArray(tl, x);
    }
#endif
    if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM)) {
        cJSON_AddNumberToObject(sp, "psram_frei", (double)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        cJSON_AddNumberToObject(sp, "psram_min", (double)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM));
        cJSON_AddNumberToObject(sp, "psram_block", (double)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
    }
}

static int job_ping(const cJSON *job, char *r, size_t cap)
{
    (void)job;
    fm_jobs_meldung(r, cap, fm_m("job_pong", 0));
    return 1;
}

/* Firmware-Update anstossen (Spec 2026-10-06-geraete-updates, 3.3); payload.v
 * optional. Quittiert wird die Annahme, das Ergebnis kommt als Meldung. */
static int job_firmware(const cJSON *job, char *r, size_t cap)
{
    const cJSON *p = cJSON_GetObjectItemCaseSensitive(job, "payload");
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(p, "v");
    return fm_update_auftrag(cJSON_IsString(v) ? v->valuestring : NULL, r, cap);
}

/* backup_now (Spec 2026-10-06-esp32-p2-backup, 3.1): Quittung sofort mit
 * "gestartet" - der Lauf dauert Minuten, der Sync darf nicht stehen. Das
 * Ergebnis kommt als Meldung. */
static int job_backup(const cJSON *job, char *r, size_t cap)
{
    const cJSON *p = cJSON_GetObjectItemCaseSensitive(job, "payload");
    const cJSON *m = cJSON_GetObjectItemCaseSensitive(p, "msno");
    return fm_backup_auftrag(cJSON_IsNumber(m) ? m->valueint : 0, r, cap);
}

/* projekt_neu (Spec 2026-10-08-esp32-p3a-projektdatei, 3.1): erzwingt eine
 * Pruefung ohne Schnellpfad; das Ergebnis kommt als Meldung */
static int job_projekt(const cJSON *job, char *r, size_t cap)
{
    const cJSON *p = cJSON_GetObjectItemCaseSensitive(job, "payload");
    const cJSON *m = cJSON_GetObjectItemCaseSensitive(p, "msno");
    return fm_projekt_auftrag(cJSON_IsNumber(m) ? m->valueint : 0, r, cap);
}

static const fm_job_handler_t HANDLER[] = { { "ping", job_ping }, { "firmware_update", job_firmware }, { "backup_now", job_backup },
                                            { "projekt_neu", job_projekt }, { "vault_resend", fm_tresor_job_resend },
                                            { "rpc_open", fm_rpc_job_open } };

static void fehler(const char *f)
{
    snprintf(s_fehler, sizeof s_fehler, "%s", f);
    ESP_LOGW(TAG, "Sync gescheitert: %s - naechster Versuch in einer Minute", f);
}

static void sync_einmal(void)
{
    fm_kopplung_t k;
    if (fm_kopplung_laden(&k) != 0) return;
    long long now = (long long)time(NULL);

    /* Selbsttest der Backup-Ablage (fm_selftest.h, wie agent/bin/fm_sync.pl):
     * Ohne gemeldetes 403 weist der Server Backups und Projektdateien mit 409
     * ab. Geprueft wird von aussen ueber das Netz, so wie ein Angreifer es
     * taete; der Status geht mit diesem Sync an den Server. */
    char st_url[256];
    int st_status = 0;
    SPERREN();
    int st_da = fm_selftest_url(s_desired, st_url, sizeof st_url) == 0;
    FREIGEBEN();
    if (st_da && fm_selftest_faellig(s_selftest_last, now) && fm_selftest_erlaubt(k.server, st_url)) {
        fm_http_antwort_t sa;
        esp_task_wdt_reset();
        if (fm_http_get(st_url, NULL, NULL, !k.lb, 512, &sa) == 0 && sa.status > 0) st_status = sa.status;
        fm_http_frei(&sa);
        esp_task_wdt_reset();
        if (st_status) {
            ESP_LOGI(TAG, "Selbsttest der Backup-Ablage: HTTP %d%s", st_status,
                     st_status == 403 ? " - gesperrt, wie es sein soll" : " - ACHTUNG, nicht gesperrt");
        } else {
            ESP_LOGW(TAG, "Selbsttest der Backup-Ablage: keine Antwort - neuer Versuch in einer Stunde");
            s_selftest_last = now - FM_SELFTEST_ABSTAND_S + FM_SELFTEST_WIEDERHOLEN_S;
        }
    }

    size_t ns = 0, ne = 0;
    s_seq++;
    SPERREN();
    cJSON *samples = fm_spool_take(s_spool, FM_SYNC_MAX, FM_SYNC_MAX_VALUES, &ns);
    cJSON *events = fm_events_take(s_events, FM_EVENTS_MAX_PER_POLL, &ne);
    FREIGEBEN();
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "v", 1);
    cJSON_AddNumberToObject(b, "seq", (double)s_seq);
    cJSON_AddNumberToObject(b, "ts", (double)now);
    cJSON_AddItemToObject(b, "ack", s_acks ? cJSON_Duplicate(s_acks, 1) : cJSON_CreateArray());
    cJSON_AddItemToObject(b, "samples", samples);
    cJSON_AddItemToObject(b, "events", events);
    if (st_status) {
        cJSON *st = cJSON_AddObjectToObject(b, "selftest");
        cJSON_AddStringToObject(st, "url", st_url);
        cJSON_AddNumberToObject(st, "status", st_status);
    }
    fm_tresor_rumpf_erweitern(b);   /* Tresor (P4a): vault, vault_widerruf */
    char *body = cJSON_PrintUnformatted(b);
    cJSON_Delete(b);
    if (!body) { fehler("speicher"); sodium_memzero(&k, sizeof k); return; }

    char pfad[200], url[300];
    snprintf(pfad, sizeof pfad, "%s/api/sync.php", k.pfad);
    snprintf(url, sizeof url, "%s/api/sync.php", k.server);
    fm_sig_headers_t h;
    if (fm_sig_headers(k.sk, k.site, "POST", pfad, (const uint8_t *)body, strlen(body), now, NULL, &h) != 0) {
        cJSON_free(body);
        sodium_memzero(&k, sizeof k);
        fehler("signatur");
        return;
    }
    fm_http_antwort_t a;
    esp_task_wdt_reset();
    int rc = fm_http_post_json(url, body, strlen(body), &h, !k.lb, 256 * 1024, &a);
    esp_task_wdt_reset();
    cJSON_free(body);
    if (rc != 0 || a.status != 200) {
        char f[24];
        snprintf(f, sizeof f, "HTTP %d", a.status);
        fm_http_frei(&a);
        sodium_memzero(&k, sizeof k);
        fehler(f);
        return;
    }
    if (!fm_sig_verify_response((const uint8_t *)a.body, a.len, a.sig, k.srvpub)) {
        fm_http_frei(&a);
        sodium_memzero(&k, sizeof k);
        fehler("antwortsignatur");   /* Antwort verworfen: nichts uebernehmen, nichts kuerzen */
        return;
    }
    sodium_memzero(&k, sizeof k);
    cJSON *ans = cJSON_ParseWithLength(a.body, a.len);
    fm_http_frei(&a);
    if (!cJSON_IsObject(ans)) {
        cJSON_Delete(ans);
        fehler("antwort_json");
        return;
    }
    cJSON *des = cJSON_DetachItemFromObjectCaseSensitive(ans, "desired");
    cJSON *acks = fm_jobs_run(cJSON_GetObjectItemCaseSensitive(ans, "jobs"), HANDLER, sizeof HANDLER / sizeof *HANDLER);
    int kuerzen = fm_sync_may_truncate(ans, ns);
    SPERREN();
    /* Quittung statt drop: hat ein voller Puffer waehrend des Syncs vorne
     * verworfen, entfernt sie keine ungesendeten Eintraege (Review W1). */
    fm_events_ack(s_events, ne);
    if (kuerzen) fm_spool_ack(s_spool, ns);
    cJSON_Delete(s_desired);
    s_desired = cJSON_IsObject(des) ? des : (cJSON_Delete(des), cJSON_CreateObject());
    FREIGEBEN();
    cJSON_Delete(s_acks);
    s_acks = acks;
    if (!kuerzen) ESP_LOGW(TAG, "Server hat nicht alle %u Datensaetze verarbeitet - nicht gekuerzt", (unsigned)ns);
    s_ok_at = now;
    s_fehler[0] = 0;
    if (st_status) s_selftest_last = now;   /* erst gemeldet, wenn der Sync durch ist */
    fm_update_sync_ok();   /* neue Firmware gilt als gut; aktiviertes Image: Neustart */
    ESP_LOGI(TAG, "Sync ok, Sequenz %lld, %u Datensaetze, %u Meldungen", s_seq, (unsigned)ns, (unsigned)ne);
    fm_chart_sync(ans);   /* Charts, Systemwerte, Elementpruefung (P3b) */
    fm_tresor_antwort(ans);         /* Tresor (P4a): Pin, Quittung, Widerruf, Namen */
    fm_tresor_einreihen_alle();
    cJSON_Delete(ans);
}

/* Signierte POSTs an den Server ueber eine gehaltene Verbindung (Backup,
 * Spec 2026-10-06-esp32-p2-backup, 3.3a). Jede Anfrage wird einzeln signiert,
 * die Antwortsignatur geprueft - wie beim Sync. */
struct fm_agent_sitzung {
    fm_kopplung_t k;
    fm_http_post_sitzung_t *h;
};

fm_agent_sitzung_t *fm_agent_sitzung_neu(void)
{
    fm_agent_sitzung_t *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    if (fm_kopplung_laden(&s->k) != 0) { free(s); return NULL; }
    char url[300];
    snprintf(url, sizeof url, "%s/api/sync.php", s->k.server);
    s->h = fm_http_post_sitzung_neu(url, !s->k.lb);
    if (!s->h) { sodium_memzero(&s->k, sizeof s->k); free(s); return NULL; }
    return s;
}

/* 0 = signierte Antwort gelesen (*status, *antwort als JSON oder NULL),
 * -1 = keine Verbindung oder falsche Antwortsignatur. */
int fm_agent_sitzung_post(fm_agent_sitzung_t *s, const char *pfad_api, const char *body, size_t len, int *status, cJSON **antwort)
{
    *antwort = NULL;
    *status = 0;
    if (!s) return -1;
    char pfad[200], url[300];
    snprintf(pfad, sizeof pfad, "%s%s", s->k.pfad, pfad_api);
    snprintf(url, sizeof url, "%s%s", s->k.server, pfad_api);
    fm_sig_headers_t h;
    if (fm_sig_headers(s->k.sk, s->k.site, "POST", pfad, (const uint8_t *)body, len, (long long)time(NULL), NULL, &h) != 0) return -1;
    fm_http_antwort_t a;
    int rc = -1;
    if (fm_http_post_sitzung_post(s->h, url, body, len, &h, 64 * 1024, &a) == 0 && a.status
        && fm_sig_verify_response((const uint8_t *)a.body, a.len, a.sig, s->k.srvpub)) {
        *status = a.status;
        *antwort = cJSON_ParseWithLength(a.body, a.len);
        rc = 0;
    }
    fm_http_frei(&a);
    return rc;
}

void fm_agent_sitzung_ende(fm_agent_sitzung_t *s)
{
    if (!s) return;
    fm_http_post_sitzung_ende(s->h);
    sodium_memzero(&s->k, sizeof s->k);
    free(s);
}

int fm_agent_post(const char *pfad_api, const char *body, size_t len, int *status, cJSON **antwort)
{
    fm_agent_sitzung_t *s = fm_agent_sitzung_neu();
    *antwort = NULL;
    *status = 0;
    if (!s) return -1;
    int rc = fm_agent_sitzung_post(s, pfad_api, body, len, status, antwort);
    fm_agent_sitzung_ende(s);
    return rc;
}

static void sync_task(void *arg)
{
    (void)arg;
    esp_task_wdt_add(NULL);
    for (;;) {
        esp_task_wdt_reset();
#if !CONFIG_FM_DEV_KEIN_SYNC
        if (fm_gekoppelt() && fm_net_hat_netz() && time(NULL) > 1700000000) sync_einmal();
#endif
        s_stack_min = (unsigned)uxTaskGetStackHighWaterMark(NULL);
        for (int i = 0; i < 60; i++) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_task_wdt_reset();
        }
    }
}


static void alloc_fehlgeschlagen(size_t size, uint32_t caps, const char *function_name)
{
    s_alloc_fehl++;
    if (size > s_alloc_groesst) { s_alloc_groesst = (uint32_t)size; s_alloc_caps = caps; s_alloc_fn = function_name; }
}

int fm_agent_start(void)
{
    heap_caps_register_failed_alloc_callback(alloc_fehlgeschlagen);
    /* LoxAPP3.json ergibt Tausende kleiner cJSON-Knoten - im PSRAM, sonst ist der
     * interne RAM schnell erschoepft. free() gibt beides frei. */
    cJSON_Hooks hk = { .malloc_fn = psram_malloc, .free_fn = free };
    cJSON_InitHooks(&hk);
    /* Puffer des Kerns (Projektdatei: Ring, Zustaende, Kopf) ebenfalls in den PSRAM */
    fm_gross_setzen(psram_calloc, heap_caps_free);
    s_lock = xSemaphoreCreateMutex();
    s_spool = fm_spool_new(512 * 1024);   /* wie das Plugin; Saetze liegen im PSRAM (cJSON-Haken) */
    s_events = fm_events_new(64);
    if (!s_lock || !s_spool || !s_events) return -1;
    fm_chart_init();   /* vor dem Sync-Task, der die Listen ablegt */
    fm_tresor_start();
    /* 12 KB: ein Sync mit TLS-Handshake braucht in der Spitze rund 8,2 KB
     * (gemessen 2026-10-12). Mit 8 KB lief der Stack ueber und zerstoerte den
     * direkt davor angelegten Mutex der Charts (Interrupt-Watchdog). */
    if (xTaskCreate(sync_task, "fm_sync", 12288, NULL, 5, NULL) != pdPASS) return -1;
    if (xTaskCreate(fm_collect_task, "fm_collect", 20480, NULL, 4, NULL) != pdPASS) return -1;
    fm_waechter_start();
    fm_netprobe_start();
    fm_update_start();
    fm_backup_start();
    return 0;
}
