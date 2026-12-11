/* Fernwartungssitzung im Geraet (Spec 2026-10-11-esp32-p4b-fernwartung, 7).
 *
 * Der Auftrag rpc_open kommt mit dem Sync; der Handler prueft ihn (fm_rpc,
 * Kern) und startet bei Erfolg wie im Fehlerfall den RPC-Task, der das
 * Ergebnis sofort an api/rpc.php meldet. Der Task lebt nur waehrend einer
 * Sitzung: sein Stapel (interner RAM) und die gehaltene TLS-Verbindung
 * kosten nur dann. Zugriff auf die Sitzung nur unter s_sperre. */
#include "fm_rpc_geraet.h"
#include "fm_agent.h"
#include "fm_http.h"
#include "fm_kopplung.h"
#include "fm_ms.h"
#include "fm_net.h"
#include "fm_netprobe.h"
#include "fm_netz.h"
#include "fm_nvs.h"
#include "fm_ringlog.h"
#include "fm_rpc.h"
#include "fm_tresor_geraet.h"
#include "fm_update.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "mbedtls/aes.h"
#include "mbedtls/sha256.h"
#include "esp_random.h"
#include "fm_b64.h"
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "sodium.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *TAG = "fm_rpc";

#define RINGLOG_GROESSE (32 * 1024)

/* ---- Sperre (beim ersten Zugriff angelegt, wie fm_tresor_geraet) ---- */
static SemaphoreHandle_t s_sperre;
static StaticSemaphore_t s_sperre_puf;
static SemaphoreHandle_t sperre(void)
{
    static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    if (!s_sperre) {
        portENTER_CRITICAL(&mux);
        if (!s_sperre) s_sperre = xSemaphoreCreateMutexStatic(&s_sperre_puf);
        portEXIT_CRITICAL(&mux);
    }
    return s_sperre;
}
#define SPERREN()   xSemaphoreTake(sperre(), portMAX_DELAY)
#define FREIGEBEN() xSemaphoreGive(sperre())

static fm_rpc_sitzung_t s_sitzung;      /* offen oder mit Ende, das noch zu melden ist */
static long long s_seit;                /* Oeffnungszeit (Epoche) */
static char s_fehler[32];               /* gescheitertes Oeffnen, noch zu melden */
static long long s_fehler_id;
static TaskHandle_t s_task;
static int s_riegel = -1;               /* -1 = noch nicht gelesen */
static volatile int s_lang;             /* laufende Netzpruefung */

/* ---- Ringlog -------------------------------------------------------- */
static fm_ringlog_t s_log;
static SemaphoreHandle_t s_log_sperre;
static vprintf_like_t s_log_vorher;

static int log_vprintf(const char *fmt, va_list ap)
{
    va_list kopie;
    va_copy(kopie, ap);
    int rc = s_log_vorher ? s_log_vorher(fmt, ap) : vprintf(fmt, ap);
    /* Nie aus einer ISR und nie blockierend: im Zweifel fehlt die Zeile im Ringlog */
    if (s_log.buf && !xPortInIsrContext() && xTaskGetSchedulerState() == taskSCHEDULER_RUNNING
        && xSemaphoreTake(s_log_sperre, 0) == pdTRUE) {
        static char z[256];   /* statisch, unter der Sperre: nicht auf dem Stack jedes loggenden Tasks */
        int n = vsnprintf(z, sizeof z, fmt, kopie);
        if (n > 0) fm_ringlog_schreiben(&s_log, z, n < (int)sizeof z ? (size_t)n : sizeof z - 1);
        xSemaphoreGive(s_log_sperre);
    }
    va_end(kopie);
    return rc;
}

void fm_rpc_ringlog_start(void)
{
    char *buf = heap_caps_malloc(RINGLOG_GROESSE, MALLOC_CAP_SPIRAM);
    s_log_sperre = xSemaphoreCreateMutex();
    if (!buf || !s_log_sperre) { free(buf); return; }
    fm_ringlog_init(&s_log, buf, RINGLOG_GROESSE);
    s_log_vorher = esp_log_set_vprintf(log_vprintf);
}

/* ---- Riegel --------------------------------------------------------- */
int fm_rpc_riegel(void)
{
    SPERREN();
    if (s_riegel < 0) {
        uint8_t v = 0;
        s_riegel = fm_nvs_get_u8("fw_erlaubt", &v) == 0 && v == 1;
    }
    int r = s_riegel;
    FREIGEBEN();
    return r;
}

int fm_rpc_riegel_setzen(int erlaubt)
{
    uint8_t k[32];
    int gesetzt = fm_tresor_k(k) == 0;
    sodium_memzero(k, sizeof k);
    if (erlaubt && !gesetzt) return -1;
    int alt = fm_rpc_riegel();
    if (alt != !!erlaubt && fm_nvs_set_u8("fw_erlaubt", erlaubt ? 1 : 0) != 0) return -2;
    SPERREN();
    s_riegel = !!erlaubt;
    TaskHandle_t t = NULL;
    if (!erlaubt && s_sitzung.offen) {
        fm_rpc_beenden(&s_sitzung, "riegel_geschlossen");
        t = s_task;
    }
    FREIGEBEN();
    if (t) xTaskNotifyGive(t);   /* sofort melden, nicht erst nach dem Takt */
    return 0;
}

/* Neues Fernwartungs-Passwort (nur vor Ort, Spec 14): eine offene Sitzung
 * wurde mit dem alten geoeffnet und endet. */
void fm_rpc_passwort_geaendert(void)
{
    SPERREN();
    TaskHandle_t t = NULL;
    if (s_sitzung.offen) {
        fm_rpc_beenden(&s_sitzung, "passwort_geaendert");
        t = s_task;
    }
    FREIGEBEN();
    if (t) xTaskNotifyGive(t);
}

/* Geplanter Neustart ausserhalb der Sitzung (Update, Seite vor Ort): Ende
 * melden, sonst fuehrt der Server die Sitzung bis Rpc::VERLOREN als offen
 * (Befund 2026-10-25). Der Neustart wartet hoechstens 5 s auf den Server. */
void fm_rpc_vor_neustart(void)
{
    SPERREN();
    TaskHandle_t t = NULL;
    if (s_sitzung.offen) {
        fm_rpc_beenden(&s_sitzung, "neustart");
        t = s_task;
    }
    FREIGEBEN();
    if (!t) return;
    xTaskNotifyGive(t);
    for (int i = 0; i < 50; i++) {
        vTaskDelay(pdMS_TO_TICKS(100));
        SPERREN();
        int gemeldet = !s_task || !s_sitzung.id;
        FREIGEBEN();
        if (gemeldet) return;
    }
}

void fm_rpc_stand(cJSON *o)
{
    uint8_t k[32];
    cJSON_AddBoolToObject(o, "gesetzt", fm_tresor_k(k) == 0);
    sodium_memzero(k, sizeof k);
    cJSON_AddBoolToObject(o, "erlaubt", fm_rpc_riegel());
    cJSON *s = cJSON_AddObjectToObject(o, "sitzung");
    SPERREN();
    cJSON_AddBoolToObject(s, "offen", s_sitzung.offen);
    if (s_sitzung.offen) {
        cJSON_AddNumberToObject(s, "seit", (double)s_seit);
        cJSON_AddNumberToObject(s, "ablauf", (double)s_sitzung.ablauf);
    }
    FREIGEBEN();
}

/* ---- Methoden -------------------------------------------------------- */
static cJSON *m_log(const cJSON *p)
{
    const cJSON *b = cJSON_GetObjectItemCaseSensitive(p, "bytes");
    size_t max = cJSON_IsNumber(b) ? (size_t)b->valuedouble : 8192;
    char *out = heap_caps_malloc(max + 1, MALLOC_CAP_SPIRAM);
    if (!out) return NULL;
    out[0] = 0;
    if (s_log.buf) {
        xSemaphoreTake(s_log_sperre, portMAX_DELAY);
        fm_ringlog_ende(&s_log, max, out, max + 1);
        xSemaphoreGive(s_log_sperre);
    }
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "text", out);
    free(out);
    return o;
}

static long long ms_jetzt(void) { return esp_timer_get_time() / 1000; }

/* TCP-Verbindungsaufbau mit Zeitgrenze; Millisekunden oder -1 */
static int tcp_probe(const struct sockaddr_in *ziel, int timeout_ms)
{
    int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s < 0) return -1;
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    long long t0 = ms_jetzt();
    int rc = connect(s, (const struct sockaddr *)ziel, sizeof *ziel);
    int dauer = -1;
    if (rc == 0) {
        dauer = (int)(ms_jetzt() - t0);
    } else if (errno == EINPROGRESS) {
        fd_set w;
        FD_ZERO(&w);
        FD_SET(s, &w);
        struct timeval tv = { .tv_sec = timeout_ms / 1000, .tv_usec = (timeout_ms % 1000) * 1000 };
        if (select(s + 1, NULL, &w, NULL, &tv) > 0) {
            int err = 0;
            socklen_t l = sizeof err;
            if (getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &l) == 0 && err == 0) dauer = (int)(ms_jetzt() - t0);
        }
    }
    close(s);
    return dauer;
}

/* "https://host[:port]/..." -> host, port */
static int url_zerlegen(const char *url, char *host, size_t cap, int *port)
{
    const char *p = strstr(url, "://");
    if (!p) return -1;
    *port = !strncmp(url, "https", 5) ? 443 : 80;
    p += 3;
    size_t n = strcspn(p, ":/");
    if (n == 0 || n >= cap) return -1;
    memcpy(host, p, n);
    host[n] = 0;
    if (p[n] == ':') *port = atoi(p + n + 1);
    return 0;
}

static cJSON *m_netz(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON *sv = cJSON_AddObjectToObject(o, "server");
    fm_kopplung_t k;
    if (fm_kopplung_laden(&k) == 0) {
        char host[128];
        int port = 0;
        if (url_zerlegen(k.server, host, sizeof host, &port) == 0) {
            struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM }, *res = NULL;
            long long t0 = ms_jetzt();
            int dns = getaddrinfo(host, NULL, &hints, &res);
            if (dns == 0 && res) {
                cJSON_AddNumberToObject(sv, "dns_ms", (double)(ms_jetzt() - t0));
                struct sockaddr_in ziel = *(struct sockaddr_in *)res->ai_addr;
                ziel.sin_port = htons((uint16_t)port);
                cJSON_AddNumberToObject(sv, "tcp_ms", tcp_probe(&ziel, 3000));
                freeaddrinfo(res);
            } else {
                cJSON_AddStringToObject(sv, "fehler", "dns");
            }
            char url[300];
            snprintf(url, sizeof url, "%s/api/hello.php", k.server);
            fm_http_antwort_t a;
            t0 = ms_jetzt();
            fm_http_get(url, NULL, NULL, !k.lb, 2048, &a);
            cJSON_AddNumberToObject(sv, "http_status", a.status);
            cJSON_AddNumberToObject(sv, "http_ms", (double)(ms_jetzt() - t0));
            fm_http_frei(&a);
        }
    }
    sodium_memzero(&k, sizeof k);
    cJSON *liste = cJSON_AddArrayToObject(o, "ms");
    fm_ms_t ms[FM_MS_MAX];
    fm_ms_laden(ms);
    long long start = ms_jetzt();
    for (int i = 0; i < FM_MS_MAX; i++) {
        if (!ms[i].belegt) continue;
        cJSON *e = cJSON_CreateObject();
        cJSON_AddNumberToObject(e, "msno", i + 1);
        if (ms_jetzt() - start > 20000) {           /* Gesamtgrenze 20 s */
            cJSON_AddStringToObject(e, "fehler", "zeit");
            cJSON_AddItemToArray(liste, e);
            continue;
        }
        struct sockaddr_in ziel = { .sin_family = AF_INET };
        ziel.sin_port = htons((uint16_t)(ms[i].https ? ms[i].port_https : ms[i].port));
        int tcp = inet_pton(AF_INET, ms[i].ip, &ziel.sin_addr) == 1 ? tcp_probe(&ziel, 3000) : -1;
        cJSON_AddNumberToObject(e, "tcp_ms", tcp);
        if (tcp >= 0) {
            char basis[64], url[96];
            fm_ms_basis(&ms[i], basis, sizeof basis);
            /* Admin-Abfrage mit den gespeicherten Zugangsdaten wie fm_ms_test:
             * zaehlt, dass der Miniserver antwortet; admin sagt, ob er sie annimmt */
            snprintf(url, sizeof url, "%s/jdev/cfg/ip", basis);
            fm_http_antwort_t a;
            long long t0 = ms_jetzt();
            fm_http_get(url, ms[i].user, ms[i].pass, 0, 2048, &a);
            cJSON_AddNumberToObject(e, "http_status", a.status);
            cJSON_AddNumberToObject(e, "http_ms", (double)(ms_jetzt() - t0));
            cJSON_AddBoolToObject(e, "admin", fm_ms_admin(&a));
            fm_http_frei(&a);
        }
        cJSON_AddItemToArray(liste, e);
    }
    sodium_memzero(ms, sizeof ms);
    return o;
}

/* Sperre der langen Methoden setzen; 0 = schon belegt. Unter dem Mutex, weil
 * RPC-Task und Netzpruefung der Seite sie zugleich wollen koennen. */
static int lang_belegen(void)
{
    SPERREN();
    int frei = !s_lang;
    if (frei) s_lang = 1;
    FREIGEBEN();
    return frei;
}

/* ---- Konfigurationsmenue der Seite (Spec 13) ------------------------- */
cJSON *fm_rpc_log_tail(size_t max)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddNumberToObject(p, "bytes", (double)max);
    cJSON *o = m_log(p);
    cJSON_Delete(p);
    return o;
}

static cJSON *s_netz_erg;               /* letztes Ergebnis der Netzpruefung (unter s_sperre) */
static long long s_netz_zeit;
static volatile int s_netz_laeuft;

static void netz_task(void *arg)
{
    (void)arg;
    cJSON *d = m_netz();
    SPERREN();
    cJSON_Delete(s_netz_erg);
    s_netz_erg = d;
    s_netz_zeit = (long long)time(NULL);
    s_netz_laeuft = 0;
    s_lang = 0;
    FREIGEBEN();
    vTaskDelete(NULL);
}

int fm_rpc_netz_starten(void)
{
    if (!lang_belegen()) return -1;
    s_netz_laeuft = 1;
    /* Stapel wie der RPC-Task: TLS zum Server, nur waehrend der Pruefung */
    if (xTaskCreate(netz_task, "fm_netzpruef", 12288, NULL, 4, NULL) != pdPASS) {
        SPERREN();
        s_netz_laeuft = 0;
        s_lang = 0;
        FREIGEBEN();
        return -2;
    }
    return 0;
}

void fm_rpc_netz_stand(cJSON *o)
{
    SPERREN();
    cJSON_AddBoolToObject(o, "laeuft", s_netz_laeuft);
    if (s_netz_erg) {
        cJSON_AddNumberToObject(o, "zeit", (double)s_netz_zeit);
        cJSON_AddItemToObject(o, "ergebnis", cJSON_Duplicate(s_netz_erg, 1));
    }
    FREIGEBEN();
}

/* Passwoerter aus der Fernwartung kommen nur als pass_k (verschluesselt mit K,
 * Spec 14 und 15.3): AES-256 fuer den CTR-Strom von fm_netz_box_oeffnen. */
static int aes_ecb(void *ctx, const uint8_t key[32], const uint8_t in[16], uint8_t out[16])
{
    (void)ctx;
    mbedtls_aes_context a;
    mbedtls_aes_init(&a);
    int r = mbedtls_aes_setkey_enc(&a, key, 256) || mbedtls_aes_crypt_ecb(&a, MBEDTLS_AES_ENCRYPT, in, out);
    mbedtls_aes_free(&a);
    return r ? -1 : 0;
}

/* 0 ok, -1 Format oder kein K, -2 Tag falsch */
int fm_rpc_pass_k_oeffnen(const char *b64, char *out, size_t cap)
{
    uint8_t K[32];
    if (fm_tresor_k(K) != 0) return -1;
    int rc = fm_netz_box_oeffnen(K, b64, aes_ecb, NULL, out, cap);
    sodium_memzero(K, sizeof K);
    return rc;
}

/* ---- Seite des Geraets in der Fernwartung (Spec 15) ------------------ */
static char s_token[65];                /* X-FM-Fern, 32 Zufallsbytes je Start */
static volatile int s_neustart_wunsch;  /* Handler der Seite: Neustart nach der Antwort */
static fm_rpc_datei_t s_dateien[3];
static int s_dateien_n;

const char *fm_rpc_fern_token(void)
{
    static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    portENTER_CRITICAL(&mux);
    if (!s_token[0]) {
        uint8_t z[32];
        esp_fill_random(z, sizeof z);
        static const char hex[] = "0123456789abcdef";
        for (int i = 0; i < 32; i++) { s_token[2 * i] = hex[z[i] >> 4]; s_token[2 * i + 1] = hex[z[i] & 15]; }
        s_token[64] = 0;
        sodium_memzero(z, sizeof z);
    }
    portEXIT_CRITICAL(&mux);
    return s_token;
}

void fm_rpc_neustart_nach_antwort(void) { s_neustart_wunsch = 1; }

void fm_rpc_dateien_setzen(const fm_rpc_datei_t *d, int n)
{
    s_dateien_n = n > 3 ? 3 : n;
    for (int i = 0; i < s_dateien_n; i++) s_dateien[i] = d[i];
}

static const fm_rpc_datei_t *datei(const char *pfad)
{
    for (int i = 0; i < s_dateien_n; i++)
        if (!strcmp(s_dateien[i].pfad, pfad)) return &s_dateien[i];
    return NULL;
}

/* web: dieselben Handler wie im Kundennetz, ueber Loopback; *code bei Fehler */
static cJSON *m_web(const cJSON *p, int *neustart, const char **code)
{
    const char *m = cJSON_GetObjectItemCaseSensitive(p, "m")->valuestring;
    const char *pfad = cJSON_GetObjectItemCaseSensitive(p, "pfad")->valuestring;
    const cJSON *r = cJSON_GetObjectItemCaseSensitive(p, "rumpf");
    char *body = r ? cJSON_PrintUnformatted(r) : NULL;
    s_neustart_wunsch = 0;
    fm_http_antwort_t a;
    fm_http_lokal(m, pfad, body, fm_rpc_fern_token(), FM_RPC_DATEN_MAX - 64, &a);
    if (body) { sodium_memzero(body, strlen(body)); cJSON_free(body); }   /* kann pass_k tragen */
    if (s_neustart_wunsch) *neustart = 1;
    if (a.status == 0) { fm_http_frei(&a); *code = "lokal"; return NULL; }
    if (a.abgeschnitten) { fm_http_frei(&a); *code = "zu_gross"; return NULL; }
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "s", a.status);
    cJSON *j = cJSON_ParseWithLength(a.body, a.len);
    cJSON_AddItemToObject(o, "j", cJSON_IsObject(j) ? j : (cJSON_Delete(j), cJSON_CreateObject()));
    fm_http_frei(&a);
    return o;
}

static cJSON *m_dateien(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON *l = cJSON_AddArrayToObject(o, "dateien");
    for (int i = 0; i < s_dateien_n; i++) {
        uint8_t h[32];
        char hex[65];
        mbedtls_sha256(s_dateien[i].daten, s_dateien[i].groesse, h, 0);
        for (int k = 0; k < 32; k++) snprintf(hex + 2 * k, 3, "%02x", h[k]);
        cJSON *e = cJSON_CreateObject();
        cJSON_AddStringToObject(e, "pfad", s_dateien[i].pfad);
        cJSON_AddNumberToObject(e, "groesse", (double)s_dateien[i].groesse);
        cJSON_AddStringToObject(e, "sha256", hex);
        cJSON_AddItemToArray(l, e);
    }
    return o;
}

static cJSON *m_datei(const cJSON *p, const char **code)
{
    const fm_rpc_datei_t *d = datei(cJSON_GetObjectItemCaseSensitive(p, "pfad")->valuestring);
    size_t ab = (size_t)cJSON_GetObjectItemCaseSensitive(p, "ab")->valuedouble;
    if (!d || ab > d->groesse) { *code = "parameter"; return NULL; }
    size_t cap = (FM_FERN_STUECK + 2) / 3 * 4 + 4, ende = 0;
    char *b = heap_caps_malloc(cap, MALLOC_CAP_SPIRAM);
    if (!b) { *code = "speicher"; return NULL; }
    if (fm_fern_stueck(d->daten, d->groesse, ab, b, cap, &ende) != 0) { free(b); *code = "parameter"; return NULL; }
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "b64", b);
    cJSON_AddNumberToObject(o, "ab", (double)ab);
    cJSON_AddNumberToObject(o, "groesse", (double)d->groesse);
    free(b);
    return o;
}

/* Ein Aufruf -> Ergebnis; *neustart = 1, wenn die Seite neu starten will */
static cJSON *ausfuehren(const fm_rpc_aufruf_t *a, int *neustart)
{
    if (!fm_rpc_methode_bekannt(a->m)) return fm_rpc_ergebnis_fehler(a->id, "methode_unbekannt");
    if (!fm_rpc_params_ok(a->m, a->p)) return fm_rpc_ergebnis_fehler(a->id, "parameter");
    const char *code = "speicher";
    cJSON *d = !strcmp(a->m, "web") ? m_web(a->p, neustart, &code)
             : !strcmp(a->m, "web.datei") ? m_datei(a->p, &code) : m_dateien();
    return d ? fm_rpc_ergebnis_ok(a->id, d) : fm_rpc_ergebnis_fehler(a->id, code);
}

/* ---- RPC-Task ------------------------------------------------------- */
static void rpc_task(void *arg)
{
    (void)arg;
    fm_agent_sitzung_t *verb = NULL;
    cJSON *ergebnisse = NULL;
    int neustart = 0;
    for (;;) {
        fm_rpc_sitzung_t s;
        char fehler[32] = "";
        long long fehler_id = 0;
        SPERREN();
        if (s_fehler[0]) {
            snprintf(fehler, sizeof fehler, "%s", s_fehler);
            fehler_id = s_fehler_id;
            s_fehler[0] = 0;
        }
        fm_rpc_abgelaufen(&s_sitzung, (long long)time(NULL));
        if (s_sitzung.offen && !s_riegel) fm_rpc_beenden(&s_sitzung, "riegel_geschlossen");
        if (neustart) fm_rpc_beenden(&s_sitzung, "neustart");
        s = s_sitzung;
        FREIGEBEN();

        if (!verb) verb = fm_agent_sitzung_neu();
        char *body;
        if (fehler[0]) {
            fm_rpc_sitzung_t f = { .id = fehler_id };
            body = fm_rpc_anfrage(&f, fehler, NULL);
        } else if (s.id) {
            body = fm_rpc_anfrage(&s, NULL, ergebnisse);
            ergebnisse = NULL;
        } else {
            break;
        }
        int status = 0;
        cJSON *ans = NULL;
        int rc = body && verb ? fm_agent_sitzung_post(verb, "/api/rpc.php", body, strlen(body), &status, &ans) : -1;
        cJSON_free(body);
        if (rc != 0) {                         /* Verbindung neu aufbauen; Ergebnisse dieses Takts sind verloren */
            fm_agent_sitzung_ende(verb);
            verb = NULL;
            if (neustart) {                    /* der Neustart wartet nicht auf den Server */
                vTaskDelay(pdMS_TO_TICKS(500));
                esp_restart();
            }
        }
        if (fehler[0]) {                       /* gescheitertes Oeffnen: einmal gemeldet */
            cJSON_Delete(ans);
            continue;                          /* eine offene Sitzung laeuft weiter */
        }

        fm_rpc_antwort_t an = { 0 };
        int intervall = 20;
        if (rc == 0 && status == 200 && fm_rpc_antwort_aus(ans, &an) == 0) {
            intervall = an.intervall;
            if (an.ende[0]) {
                SPERREN();
                if (s_sitzung.id == s.id) fm_rpc_beenden(&s_sitzung, an.ende);
                FREIGEBEN();
                ESP_LOGI(TAG, "Fernwartung beendet: %s", an.ende);
            } else if (s.offen) {
                for (int i = 0; i < an.n; i++) {
                    if (!ergebnisse) ergebnisse = cJSON_CreateArray();
                    cJSON_AddItemToArray(ergebnisse, ausfuehren(&an.a[i], &neustart));
                }
            }
            fm_rpc_antwort_frei(&an);
        } else if (rc == 0 && status == 409) {  /* Server kennt die Sitzung nicht (mehr) */
            SPERREN();
            if (s_sitzung.id == s.id) { s_sitzung.offen = 0; s_sitzung.ende[0] = 0; s_sitzung.id = 0; }
            FREIGEBEN();
        }
        cJSON_Delete(ans);

        if (!s.offen && rc == 0) {             /* Ende ist gemeldet */
            SPERREN();
            int weiter = s_sitzung.id != s.id || s_fehler[0];   /* inzwischen neue Sitzung? */
            if (!weiter) memset(&s_sitzung, 0, sizeof s_sitzung);
            FREIGEBEN();
            if (neustart) {
                ESP_LOGW(TAG, "Neustart aus der Fernwartung");
                vTaskDelay(pdMS_TO_TICKS(500));
                esp_restart();
            }
            if (!weiter) break;
            continue;
        }
        SPERREN();
        int leer = !s_sitzung.id && !s_fehler[0];
        FREIGEBEN();
        if (leer) break;
        if (ergebnisse || neustart) continue;  /* Ergebnisse sofort liefern */
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(intervall * 1000));
    }
    cJSON_Delete(ergebnisse);
    fm_agent_sitzung_ende(verb);
    SPERREN();
    s_task = NULL;
    FREIGEBEN();
    vTaskDelete(NULL);
}

/* Task starten oder wecken; unter s_sperre aufrufen */
static void task_wecken(void)
{
    if (s_task) { xTaskNotifyGive(s_task); return; }
    if (xTaskCreate(rpc_task, "fm_rpc", 12288, NULL, 4, &s_task) != pdPASS) {
        s_task = NULL;
        ESP_LOGE(TAG, "RPC-Task nicht gestartet");
    }
}

int fm_rpc_job_open(const cJSON *job, char *r, size_t cap)
{
    fm_kopplung_t k;
    char geraet[100] = "";
    if (fm_kopplung_laden(&k) == 0) snprintf(geraet, sizeof geraet, "%s", k.site);
    sodium_memzero(&k, sizeof k);
    uint8_t K[32];
    int mit_k = fm_tresor_k(K) == 0;
    fm_rpc_sitzung_t neu;
    char code[32];
    int riegel = fm_rpc_riegel();
    long long jetzt = (long long)time(NULL);
    int rc = fm_rpc_oeffnen_pruefen(job, riegel, mit_k ? K : NULL, geraet, jetzt, &neu, code, sizeof code);
    sodium_memzero(K, sizeof K);
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(job, "id");
    SPERREN();
    if (rc == 0) {
        s_sitzung = neu;              /* eine offene Sitzung wird ersetzt (der Server hat sie beendet) */
        s_seit = jetzt;
        ESP_LOGI(TAG, "Fernwartung geoeffnet (Sitzung %lld)", neu.id);
    } else {
        snprintf(s_fehler, sizeof s_fehler, "%s", code);
        s_fehler_id = cJSON_IsNumber(id) ? (long long)id->valuedouble : 0;
        ESP_LOGW(TAG, "Fernwartung abgelehnt: %s", code);
    }
    if (rc == 0 || s_fehler_id) task_wecken();
    FREIGEBEN();
    snprintf(r, cap, "%s", rc == 0 ? "ok" : code);
    return rc == 0;
}
