#include "fm_web.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_http_server.h"
#include "lwip/sockets.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "cJSON.h"
#include "sodium.h"
#include "sdkconfig.h"
#include "fm_net.h"
#include "fm_box.h"
#include "fm_b64.h"
#include "esp_random.h"
#include "fm_auth.h"
#include "fm_kopplung.h"
#include "fm_ms.h"
#include "fm_agent.h"
#include "fm_tresor_geraet.h"
#include "fm_rpc_geraet.h"
#include "fm_netprobe.h"
#include "fm_update.h"
#include "fm_sfw.h"
#include "fm_netz.h"
#include "fm_nvs.h"

static const char *TAG = "fm_web";

#if CONFIG_FM_DEV_OTA
#define FM_BUILD_TYP "dev"
#else
#define FM_BUILD_TYP "release"
#endif

extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[]   asm("_binary_index_html_end");
extern const char app_js_start[]     asm("_binary_app_js_start");
extern const char app_js_end[]       asm("_binary_app_js_end");
extern const char nacl_start[]       asm("_binary_nacl_fast_min_js_start");
extern const char nacl_end[]         asm("_binary_nacl_fast_min_js_end");
extern const char fwpw_start[]       asm("_binary_fwpw_js_start");
extern const char fwpw_end[]         asm("_binary_fwpw_js_end");
extern const char wortliste_start[]  asm("_binary_vault_wortliste_js_start");
extern const char wortliste_end[]    asm("_binary_vault_wortliste_js_end");
extern const char zxcvbn_start[]     asm("_binary_zxcvbn_js_gz_start");
extern const char zxcvbn_end[]       asm("_binary_zxcvbn_js_gz_end");

static fm_netcfg_t s_getestet;      /* zuletzt erfolgreich getestete Einstellung, nur RAM */
static int s_getestet_ok;

/* Verbindungstest im Hintergrund: Verbindet sich der Client-Teil, wechselt das
 * Einrichtungs-WLAN auf den Kanal des Kunden-WLANs, und die Teilnehmer verbinden
 * sich neu - eine wartende HTTP-Antwort ginge dabei verloren. Die Seite fragt
 * deshalb nach (GET /api/netz/test). */
typedef enum { TEST_KEINER, TEST_LAEUFT, TEST_OK, TEST_FEHLER } test_zustand_t;
static volatile test_zustand_t s_test = TEST_KEINER;
static fm_netcfg_t s_test_cfg;
static char s_test_ip[16], s_test_fehler[24];

static volatile test_zustand_t s_kop = TEST_KEINER;
static char s_kop_code[400], s_kop_name[64];
static cJSON *s_kop_erg;

/* ---------------------------------------------------------------- Hilfen */

/* Empfangenen Rumpf freigeben: vorher JEDEN Text ueberschreiben. cJSON_Delete
 * gibt nur frei - Miniserver-, WLAN- und Admin-Passwoerter blieben sonst im
 * Heap stehen (Review P1a). */
static void wischen(cJSON *x)
{
    for (; x; x = x->next) {
        if (x->valuestring) sodium_memzero(x->valuestring, strlen(x->valuestring));
        if (x->child) wischen(x->child);
    }
}
static void rumpf_frei(cJSON *o)
{
    if (!o) return;
    wischen(o->child);
    if (o->valuestring) sodium_memzero(o->valuestring, strlen(o->valuestring));
    cJSON_Delete(o);
}

static esp_err_t senden(httpd_req_t *req, const char *status, cJSON *o)
{
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t e = httpd_resp_sendstr(req, s ? s : "{}");
    cJSON_free(s);
    return e;
}

static esp_err_t fehler(httpd_req_t *req, const char *status, const char *code)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", 0);
    cJSON_AddStringToObject(o, "fehler", code);
    return senden(req, status, o);
}

static esp_err_t ok(httpd_req_t *req, cJSON *o)
{
    if (!o) o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", 1);
    return senden(req, "200 OK", o);
}

/* DNS-Rebinding (Review P1a): Solange kein Admin-Passwort gesetzt ist, koennte
 * eine fremde Seite ueber eine umgebundene Domain das Passwort setzen. Bis dahin
 * nur ueber eine IP-Adresse oder den eigenen mDNS-Namen. Browser senden den
 * Kopf immer; ohne ihn ist es kein Browser und damit kein Rebinding. */
static int host_ok(httpd_req_t *req)
{
    if (fm_auth_admin_gesetzt()) return 1;
    size_t n = httpd_req_get_hdr_value_len(req, "Host");
    if (n == 0) return 1;
    char h[80], m[40];
    if (n >= sizeof h || httpd_req_get_hdr_value_str(req, "Host", h, sizeof h) != ESP_OK) return 0;
    snprintf(m, sizeof m, "%s.local", fm_net_mdns_name());
    return fm_netz_host_ok(h, m);
}

/* JSON-Rumpf, hoechstens 2 KB. NULL bei Fehler (Antwort ist dann gesendet).
 * Alle POSTs mit JSON laufen hier durch - auch die Pruefung des Host-Kopfs. */
static cJSON *rumpf(httpd_req_t *req)
{
    if (!host_ok(req)) {
        fehler(req, "403 Forbidden", "host");
        return NULL;
    }
    if (req->content_len == 0 || req->content_len > 2048) {
        fehler(req, "413 Payload Too Large", "rumpf_groesse");
        return NULL;
    }
    char buf[2049];
    size_t n = 0;
    while (n < req->content_len) {
        int r = httpd_req_recv(req, buf + n, req->content_len - n);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (r <= 0) return NULL;
        n += (size_t)r;
    }
    buf[n] = 0;
    cJSON *o = cJSON_ParseWithLength(buf, n);
    sodium_memzero(buf, n);
    if (!cJSON_IsObject(o)) {
        rumpf_frei(o);
        fehler(req, "400 Bad Request", "kein_json");
        return NULL;
    }
    return o;
}

static const char *text(const cJSON *o, const char *k)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

static int einrichtung_offen(void)
{
    return fm_state_stufe() == FM_S1 || fm_net_ap_offen();
}

static void neustart_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(1500));
    fm_rpc_vor_neustart();
    esp_restart();
}

static void neustart_bald(void)
{
    xTaskCreate(neustart_task, "fm_neustart", 2048, NULL, 5, NULL);
}

/* Neustart aus der Seite: in der Fernwartung erst, wenn der RPC-Task die
 * Antwort ausgeliefert hat (Spec P4b 15.3), sonst gleich */
static void neustart_seite(httpd_req_t *req)
{
    if (fm_auth_fern(req)) fm_rpc_neustart_nach_antwort();
    else neustart_bald();
}

/* Kam die Anfrage ueber das Einrichtungs-WLAN (lokale Adresse 192.168.4.1)? */
static int ueber_ap(httpd_req_t *req)
{
    struct sockaddr_in6 lokal;
    socklen_t l = sizeof lokal;
    int fd = httpd_req_to_sockfd(req);
    if (fd < 0 || getsockname(fd, (struct sockaddr *)&lokal, &l) != 0) return 0;
    uint32_t ip4 = 0;
    if (lokal.sin6_family == AF_INET) ip4 = ((struct sockaddr_in *)&lokal)->sin_addr.s_addr;
    else if (lokal.sin6_family == AF_INET6 && IN6_IS_ADDR_V4MAPPED(&lokal.sin6_addr)) memcpy(&ip4, &lokal.sin6_addr.s6_addr[12], 4);
    return ip4 == htonl((192u << 24) | (168u << 16) | (4u << 8) | 1u);
}

/* Sitzungen gelten nur im Kundennetz. Das Einrichtungs-WLAN hat ein
 * oeffentlich bekanntes Passwort - wer dort mitschneidet, laese Anmeldung und
 * Cookie im Klartext (Review K1). */
static int sitzung_ok(httpd_req_t *req)
{
    return !ueber_ap(req) && fm_auth_sitzung_ok(req);
}

/* Einmal-Challenge fuer das verschluesselte Paket im Taster-Modus: eine
 * mitgeschnittene Box laesst sich nicht wiederholen (Review W2). */
static unsigned char s_chal[16];
static int64_t s_chal_bis;
#define CHALLENGE_US (300LL * 1000000)

static int challenge_ok(const char *c)
{
    unsigned char b[sizeof s_chal];
    size_t n = 0;
    int ok = c && s_chal_bis > esp_timer_get_time() && fm_b64u_decode(c, b, sizeof b, &n) == 0 && n == sizeof s_chal
             && sodium_memcmp(b, s_chal, sizeof s_chal) == 0;
    s_chal_bis = 0;   /* in jedem Fall verbraucht */
    return ok;
}

/* Taster-Modus ueber das Einrichtungs-WLAN: Challenge, Admin-Passwort und
 * Netzdaten kommen in EINER Box ("box"), damit sich weder die Box wiederholen
 * noch die Netzdaten daneben austauschen lassen. Liefert den Inhalt (Aufrufer
 * gibt frei) oder NULL nach Fehlerantwort. */
/* Geheimnis in einem cJSON-Knoten vor dem Freigeben ueberschreiben. */
static void geheim_loeschen(cJSON *o, const char *k)
{
    cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    if (cJSON_IsString(v) && v->valuestring) sodium_memzero(v->valuestring, strlen(v->valuestring));
}

static cJSON *ap_box_oeffnen(httpd_req_t *req, const cJSON *o)
{
    char *klar = calloc(1, 768);
    if (!klar) { fehler(req, "500 Internal Server Error", "kein_speicher"); return NULL; }
    if (fm_box_open(cJSON_GetObjectItemCaseSensitive(o, "box"), klar, 768) != 0) {
        free(klar);
        fehler(req, "403 Forbidden", "admin_noetig");
        return NULL;
    }
    cJSON *in = cJSON_Parse(klar);
    sodium_memzero(klar, 768);
    free(klar);
    if (!cJSON_IsObject(in)) { rumpf_frei(in); fehler(req, "400 Bad Request", "ungueltig"); return NULL; }
    const cJSON *c = cJSON_GetObjectItemCaseSensitive(in, "challenge");
    if (!challenge_ok(cJSON_IsString(c) ? c->valuestring : NULL)) {
        rumpf_frei(in);
        fehler(req, "403 Forbidden", "challenge");
        return NULL;
    }
    if (fm_auth_admin_gesetzt()) {
        const cJSON *a = cJSON_GetObjectItemCaseSensitive(in, "admin");
        int r = fm_auth_pruefen(cJSON_IsString(a) ? a->valuestring : "");
        if (r != 1) {
            rumpf_frei(in);
            if (r == -2) fehler(req, "429 Too Many Requests", "gesperrt");
            else fehler(req, "403 Forbidden", "falsch");
            return NULL;
        }
    }
    return in;
}

/* ------------------------------------------------------------- Statisches */

static esp_err_t datei(httpd_req_t *req, const char *start, const char *ende, const char *typ)
{
    httpd_resp_set_type(req, typ);
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    return httpd_resp_send(req, start, ende - start - 1);   /* EMBED_TXTFILES haengt NUL an */
}

/* Captive Portal: Kommt eine Anfrage ueber das Einrichtungs-WLAN (lokale Adresse
 * 192.168.4.1) mit fremdem Host - die Pruefanfrage des Handys nach dem Verbinden,
 * z. B. connectivitycheck.gstatic.com -, leitet der Server auf die Seite weiter.
 * Das Handy erkennt daran das Portal und oeffnet sie von selbst. */
static int portal_umleiten(httpd_req_t *req)
{
    if (!ueber_ap(req)) return 0;
    char host[64] = "";
    if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof host) == ESP_OK && !strcmp(host, "192.168.4.1")) return 0;
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_send(req, NULL, 0);
    return 1;
}

static esp_err_t h_index(httpd_req_t *req)
{
    if (portal_umleiten(req)) return ESP_OK;
    return datei(req, index_html_start, index_html_end, "text/html; charset=utf-8");
}
static esp_err_t h_app(httpd_req_t *req)   { return datei(req, app_js_start, app_js_end, "text/javascript; charset=utf-8"); }
static esp_err_t h_nacl(httpd_req_t *req)  { return datei(req, nacl_start, nacl_end, "text/javascript; charset=utf-8"); }
static esp_err_t h_fwpw(httpd_req_t *req)  { return datei(req, fwpw_start, fwpw_end, "text/javascript; charset=utf-8"); }
static esp_err_t h_wortliste(httpd_req_t *req) { return datei(req, wortliste_start, wortliste_end, "text/javascript; charset=utf-8"); }
/* zxcvbn (1,3 MB gepackt): die Seite haengt ?v=<Firmware> an, deshalb darf der
 * Browser es lange behalten - ueber LAN dauert ein Abruf einige Sekunden */
static esp_err_t h_zxcvbn(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/javascript; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=2592000");
    return httpd_resp_send(req, zxcvbn_start, zxcvbn_end - zxcvbn_start);
}

/* ------------------------------------------------------------------ /api */

static esp_err_t h_status(httpd_req_t *req)
{
    fm_stufe_t st = fm_state_stufe();
    int admin = fm_auth_admin_gesetzt();
    int an = admin && sitzung_ok(req);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "stufe", st);
    cJSON_AddStringToObject(o, "fw", CONFIG_FM_FW_VERSION);
    cJSON_AddStringToObject(o, "chip", CONFIG_IDF_TARGET);
    cJSON_AddStringToObject(o, "build", FM_BUILD_TYP);
    cJSON_AddBoolToObject(o, "admin_gesetzt", admin);
    cJSON_AddBoolToObject(o, "angemeldet", an);
    cJSON_AddBoolToObject(o, "ueber_ap", ueber_ap(req));
    /* Ohne Anmeldung nach dem Setzen des Admin-Passworts nur, was die
     * Anmeldeseite braucht (Spec P1a, 6: "nur Stufe und Firmware"; Review
     * P1a). Vor dem Admin-Passwort braucht die Einrichtung alles. */
    int offen = st == FM_S1 || an || !admin;
    char md[40];
    snprintf(md, sizeof md, "%s.local", fm_net_mdns_name());
    cJSON_AddStringToObject(o, "mdns", md);   /* Kopfzeile; im LAN ohnehin per mDNS angekuendigt */
    if (offen) {
        cJSON_AddNumberToObject(o, "laufzeit_s", (double)(esp_timer_get_time() / 1000000));
        cJSON_AddNumberToObject(o, "neustart_grund", (double)esp_reset_reason());
    }
    cJSON *ap = cJSON_AddObjectToObject(o, "ap");
    cJSON_AddBoolToObject(ap, "offen", fm_net_ap_offen());
    if (offen || fm_net_ap_offen()) {   /* der Name des offenen Einrichtungs-WLANs ist ohnehin sichtbar */
        cJSON_AddNumberToObject(ap, "rest_s", fm_net_ap_rest_s());
        cJSON_AddStringToObject(ap, "ssid", fm_net_ap_ssid());
    }
    if (st == FM_S1 || an || (st == FM_S2 && !admin)) {
        char ip[16] = "";
        int rssi = 0;
        fm_netcfg_t c;
        cJSON *n = cJSON_AddObjectToObject(o, "netz");
        if (fm_nvs_netz_lesen(&c) == 0) {
            cJSON_AddStringToObject(n, "modus", c.modus);
            if (!strcmp(c.modus, "wlan")) cJSON_AddStringToObject(n, "ssid", c.ssid);
            sodium_memzero(&c, sizeof c);
        }
        cJSON_AddBoolToObject(n, "verbunden", fm_net_hat_netz());
        if (fm_net_ip(ip, sizeof ip) == 0) cJSON_AddStringToObject(n, "ip", ip);
        if (fm_net_rssi(&rssi) == 0) cJSON_AddNumberToObject(n, "rssi", rssi);
        cJSON_AddBoolToObject(n, "lan_hardware", fm_net_hat_lan_hardware());
        char m[40];
        snprintf(m, sizeof m, "%s.local", fm_net_mdns_name());
        cJSON_AddStringToObject(n, "mdns", m);
    }
    if (an) {
        char g[64] = "";
        fm_nvs_get_str("geraet", g, sizeof g);
        cJSON_AddStringToObject(o, "geraet", g);
        fm_kopplung_t k;
        int gek = fm_kopplung_laden(&k) == 0;
        cJSON_AddBoolToObject(o, "gekoppelt", gek);
        if (gek) {
            char sn[100] = "";   /* Name des Standorts aus der Kopplung (seit 2026-10-16), sonst die Kennung */
            fm_nvs_get_str("sname", sn, sizeof sn);
            cJSON_AddStringToObject(o, "standort", sn[0] ? sn : k.site);
            cJSON_AddStringToObject(o, "partner", k.partner);
        }
        sodium_memzero(&k, sizeof k);
        fm_ms_t ms[FM_MS_MAX];
        cJSON_AddNumberToObject(o, "miniserver", fm_ms_laden(ms));
        sodium_memzero(ms, sizeof ms);
        if (gek) {
            fm_agent_status(o);
            fm_rpc_stand(cJSON_AddObjectToObject(o, "fernwartung"));   /* Kachel und Schalter des Menues */
        }
    }
    return senden(req, "200 OK", o);
}

/* Stufe 2 ist fertig, wenn Admin-Passwort, Kopplung und mindestens ein
 * Miniserver da sind (Spec P1a, Abschnitt 2). */
static void stufe2_pruefen(void)
{
    if (fm_state_stufe() != FM_S2 || !fm_auth_admin_gesetzt() || !fm_gekoppelt()) return;
    fm_ms_t ms[FM_MS_MAX];
    int n = fm_ms_laden(ms);
    sodium_memzero(ms, sizeof ms);
    if (n > 0 && fm_state_stufe2_abschliessen() == 0) ESP_LOGI(TAG, "Stufe 2 abgeschlossen - Betrieb");
}

static int angemeldet_im_kundennetz(httpd_req_t *req)
{
    if (fm_state_stufe() == FM_S1) { fehler(req, "409 Conflict", "erst_netz"); return 0; }
    if (ueber_ap(req)) { fehler(req, "403 Forbidden", "nicht_ueber_einrichtungs_wlan"); return 0; }
    if (!fm_auth_sitzung_ok(req)) { fehler(req, "401 Unauthorized", "anmeldung_noetig"); return 0; }
    return 1;
}

static esp_err_t h_geraet(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    const char *n = text(o, "name");
    int rc = (n && strlen(n) < 64) ? fm_nvs_set_str("geraet", n) : -1;
    rumpf_frei(o);
    return rc == 0 ? ok(req, NULL) : fehler(req, "400 Bad Request", "ungueltig");
}

/* Kopplung im Hintergrund: zwei TLS-Verbindungen mit Zertifikatspruefung
 * brauchen mehr Stack, als der Webserver-Task hat, und auf schwachem WLAN
 * laenger als ein fetch() wartet. Die Seite fragt nach (GET /api/kopplung). */
static void kopplung_task(void *arg)
{
    (void)arg;
    char f[32] = "";
    cJSON *e = cJSON_CreateObject();
    int rc = fm_enroll(s_kop_code, s_kop_name, e, f, sizeof f);
    sodium_memzero(s_kop_code, sizeof s_kop_code);
    ESP_LOGI(TAG, "Kopplung: %s, Stackreserve %u Byte", rc == 0 ? "ok" : f, (unsigned)uxTaskGetStackHighWaterMark(NULL));
    if (rc != 0) cJSON_AddStringToObject(e, "fehler", f);
    else stufe2_pruefen();
    cJSON_Delete(s_kop_erg);
    s_kop_erg = e;
    s_kop = rc == 0 ? TEST_OK : TEST_FEHLER;
    vTaskDelete(NULL);
}

static esp_err_t h_kopplung(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    if (fm_gekoppelt() && !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "neu"))) {
        rumpf_frei(o);
        return fehler(req, "409 Conflict", "schon_gekoppelt");
    }
    if (s_kop == TEST_LAEUFT) {
        rumpf_frei(o);
        return fehler(req, "409 Conflict", "kopplung_laeuft");
    }
    const char *code = text(o, "code");
    snprintf(s_kop_code, sizeof s_kop_code, "%s", code ? code : "");
    rumpf_frei(o);
    s_kop_name[0] = 0;
    fm_nvs_get_str("geraet", s_kop_name, sizeof s_kop_name);
    if (!s_kop_name[0]) snprintf(s_kop_name, sizeof s_kop_name, "%s", fm_net_mdns_name());
    s_kop = TEST_LAEUFT;
    if (xTaskCreate(kopplung_task, "fm_kopplung", 16384, NULL, 5, NULL) != pdPASS) {
        s_kop = TEST_KEINER;
        sodium_memzero(s_kop_code, sizeof s_kop_code);
        return fehler(req, "500 Internal Server Error", "kein_speicher");
    }
    cJSON *a = cJSON_CreateObject();
    cJSON_AddBoolToObject(a, "laeuft", 1);
    return ok(req, a);
}

static esp_err_t h_kopplung_ergebnis(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    static const char *namen[] = { "keiner", "laeuft", "ok", "fehler" };
    cJSON *a = (s_kop == TEST_OK || s_kop == TEST_FEHLER) && s_kop_erg ? cJSON_Duplicate(s_kop_erg, 1) : cJSON_CreateObject();
    cJSON_AddStringToObject(a, "zustand", namen[s_kop]);
    return ok(req, a);
}

static esp_err_t h_ms_liste(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    fm_ms_t ms[FM_MS_MAX];
    fm_ms_laden(ms);
    cJSON *o = cJSON_CreateObject();
    cJSON *l = cJSON_AddArrayToObject(o, "liste");
    for (int i = 0; i < FM_MS_MAX; i++) {
        if (!ms[i].belegt) continue;
        cJSON *m = cJSON_CreateObject();
        cJSON_AddNumberToObject(m, "msno", i + 1);
        cJSON_AddStringToObject(m, "name", ms[i].name);
        cJSON_AddStringToObject(m, "ip", ms[i].ip);
        cJSON_AddNumberToObject(m, "port", ms[i].port);
        cJSON_AddNumberToObject(m, "port_https", ms[i].port_https);
        cJSON_AddBoolToObject(m, "https", ms[i].https);
        cJSON_AddStringToObject(m, "user", ms[i].user);
        cJSON_AddBoolToObject(m, "pass_gesetzt", ms[i].pass[0] != 0);   /* nie das Passwort selbst */
        cJSON_AddItemToArray(l, m);
    }
    sodium_memzero(ms, sizeof ms);
    return ok(req, o);
}

/* Formularwerte ueber einen gespeicherten Eintrag legen; ohne "pass" bleibt das alte. */
/* NULL ok, sonst Fehlercode. In der Fernwartung kommt das Passwort nur als
 * pass_k (mit K verschluesselt, Spec P4b 15.3), nie im Klartext ueber den Server. */
static const char *ms_aus_rumpf(const cJSON *o, fm_ms_t *m, int fern)
{
    const char *s;
    const cJSON *v;
    if (fern && cJSON_GetObjectItemCaseSensitive(o, "pass")) return "klartext_abgelehnt";
    /* Zu lang wird abgelehnt, nicht still verworfen (Review P1a) */
    if ((s = text(o, "name"))) { if (strlen(s) >= sizeof m->name) return "ungueltig"; strcpy(m->name, s); }
    if ((s = text(o, "ip"))) { if (strlen(s) >= sizeof m->ip) return "ungueltig"; strcpy(m->ip, s); }
    if ((s = text(o, "user"))) { if (strlen(s) >= sizeof m->user) return "ungueltig"; strcpy(m->user, s); }
    if (fern && (s = text(o, "pass_k"))) {
        if (fm_rpc_pass_k_oeffnen(s, m->pass, sizeof m->pass) != 0) return "pass_k";
    } else if ((s = text(o, "pass"))) {
        if (strlen(s) >= sizeof m->pass) return "pass_lang";
        strcpy(m->pass, s);
    }
    if (cJSON_IsNumber(v = cJSON_GetObjectItemCaseSensitive(o, "port"))) m->port = v->valueint;
    if (cJSON_IsNumber(v = cJSON_GetObjectItemCaseSensitive(o, "port_https"))) m->port_https = v->valueint;
    if ((v = cJSON_GetObjectItemCaseSensitive(o, "https"))) m->https = cJSON_IsTrue(v);
    if (!m->port) m->port = 80;
    if (!m->port_https) m->port_https = 443;
    return NULL;
}

static esp_err_t h_ms_aendern(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    fm_ms_t ms[FM_MS_MAX];
    fm_ms_laden(ms);
    const cJSON *nr = cJSON_GetObjectItemCaseSensitive(o, "msno");
    int msno = cJSON_IsNumber(nr) ? nr->valueint : 0;
    const char *aktion = text(o, "aktion");
    esp_err_t e;
    if (aktion && !strcmp(aktion, "loeschen")) {
        e = (msno >= 1 && msno <= FM_MS_MAX && fm_ms_loeschen(msno) == 0) ? ok(req, NULL) : fehler(req, "400 Bad Request", "nummer");
    } else {
        if (msno == 0) for (int i = 0; i < FM_MS_MAX; i++) if (!ms[i].belegt) { msno = i + 1; break; }
        if (msno < 1 || msno > FM_MS_MAX) {
            e = fehler(req, "409 Conflict", "voll");
        } else {
            fm_ms_t m = ms[msno - 1];
            const char *fk = ms_aus_rumpf(o, &m, fm_auth_fern(req));
            char f[24];
            if (fk) {
                e = fehler(req, "400 Bad Request", fk);
            } else if (fm_ms_speichern(msno, &m, f, sizeof f) == 0) {
                cJSON *a = cJSON_CreateObject();
                cJSON_AddNumberToObject(a, "msno", msno);
                e = ok(req, a);
                stufe2_pruefen();
            } else {
                e = fehler(req, "400 Bad Request", f);
            }
            sodium_memzero(&m, sizeof m);
        }
    }
    sodium_memzero(ms, sizeof ms);
    rumpf_frei(o);
    return e;
}

static esp_err_t h_ms_test(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    fm_ms_t ms[FM_MS_MAX], m;
    fm_ms_laden(ms);
    const cJSON *nr = cJSON_GetObjectItemCaseSensitive(o, "msno");
    int msno = cJSON_IsNumber(nr) ? nr->valueint : 0;
    memset(&m, 0, sizeof m);
    if (msno >= 1 && msno <= FM_MS_MAX) m = ms[msno - 1];
    sodium_memzero(ms, sizeof ms);
    const char *fk = ms_aus_rumpf(o, &m, fm_auth_fern(req));
    rumpf_frei(o);
    if (fk) {
        sodium_memzero(&m, sizeof m);
        return fehler(req, "400 Bad Request", fk);
    }
    if (!fm_ms_ip_privat(m.ip)) {
        sodium_memzero(&m, sizeof m);
        return fehler(req, "400 Bad Request", "ip_nicht_privat");
    }
    cJSON *a = cJSON_CreateObject();
    fm_ms_test(&m, a);
    sodium_memzero(&m, sizeof m);
    return ok(req, a);
}

static esp_err_t h_schluessel(httpd_req_t *req)
{
    char pub[64];
    /* im Betrieb nur angemeldet: das Fernwartungs-Passwort geht als Box (Spec P4a, 5.6) */
    if (!einrichtung_offen() && !sitzung_ok(req)) return fehler(req, "403 Forbidden", "nicht_im_einrichtungsmodus");
    if (fm_box_pub_b64u(pub, sizeof pub) != 0) return fehler(req, "500 Internal Server Error", "kein_schluessel");
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "pub", pub);
    /* Neue Einmal-Challenge je Abruf, 5 min gueltig, mit dem ersten Paket verbraucht */
    char ch[32];
    esp_fill_random(s_chal, sizeof s_chal);
    s_chal_bis = esp_timer_get_time() + CHALLENGE_US;
    if (fm_b64u_encode(s_chal, sizeof s_chal, ch, sizeof ch) == 0) cJSON_AddStringToObject(o, "challenge", ch);
    return ok(req, o);
}

static esp_err_t h_scan(httpd_req_t *req)
{
    /* im Betrieb angemeldet ebenfalls (Netzwerk ohne Taster, Spec P4b 14) */
    if (!einrichtung_offen() && !(!ueber_ap(req) && fm_auth_sitzung_ok(req)))
        return fehler(req, "403 Forbidden", "nicht_im_einrichtungsmodus");
    cJSON *o = cJSON_CreateObject();
    cJSON *l = cJSON_AddArrayToObject(o, "netze");
    if (fm_net_scan(l) != 0) {
        rumpf_frei(o);
        return fehler(req, "500 Internal Server Error", "scan");
    }
    return ok(req, o);
}

static void test_task(void *arg)
{
    (void)arg;
    char ip[16] = "", f[24] = "";
    vTaskDelay(pdMS_TO_TICKS(500));   /* erst die Antwort auf den Start hinauslassen */
    int rc = fm_net_test(&s_test_cfg, ip, sizeof ip, f, sizeof f, 20);
    if (rc == 0) {
        s_getestet = s_test_cfg;
        s_getestet_ok = 1;
        snprintf(s_test_ip, sizeof s_test_ip, "%s", ip);
        s_test = TEST_OK;
    } else {
        snprintf(s_test_fehler, sizeof s_test_fehler, "%s", f);
        s_test = TEST_FEHLER;
    }
    sodium_memzero(&s_test_cfg, sizeof s_test_cfg);
    vTaskDelete(NULL);
}

static int ip_ok(const char *s)
{
    esp_ip4_addr_t a;
    return s && esp_netif_str_to_ip4(s, &a) == ESP_OK;
}

static esp_err_t h_netz_test(httpd_req_t *req)
{
    if (!einrichtung_offen()) return fehler(req, "403 Forbidden", "nicht_im_einrichtungsmodus");
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    /* Nach der Einrichtung nur mit Admin-Passwort: im Kundennetz als Sitzung,
     * ueber das Einrichtungs-WLAN als ein Paket mit Challenge (ap_box_oeffnen). */
    int innen = 0;
    if (fm_state_stufe() != FM_S1 && !sitzung_ok(req)) {
        if (!ueber_ap(req)) { rumpf_frei(o); return fehler(req, "401 Unauthorized", "anmeldung_noetig"); }
        cJSON *in = ap_box_oeffnen(req, o);
        rumpf_frei(o);
        if (!in) return ESP_OK;
        geheim_loeschen(in, "admin");
        o = in;
        innen = 1;
    }
    if (!innen && cJSON_GetObjectItemCaseSensitive(o, "pass")) {
        rumpf_frei(o);
        return fehler(req, "400 Bad Request", "klartext_abgelehnt");   /* nur verschluesselt als pass_box */
    }
    fm_netcfg_t c;
    memset(&c, 0, sizeof c);
    const char *modus = text(o, "modus");
    int gueltig = 0;
    if (modus && !strcmp(modus, "wlan")) {
        const char *ssid = text(o, "ssid");
        const cJSON *box = cJSON_GetObjectItemCaseSensitive(o, "pass_box");
        if (ssid && *ssid && strlen(ssid) < sizeof c.ssid) {
            strcpy(c.modus, "wlan");
            strcpy(c.ssid, ssid);
            c.dhcp = 1;
            if (innen) {
                const char *p = text(o, "pass");   /* im verschluesselten Paket */
                gueltig = !p || strlen(p) < sizeof c.pass;
                if (p && gueltig) strcpy(c.pass, p);
                geheim_loeschen(o, "pass");
            } else {
                gueltig = !box || fm_box_open(box, c.pass, sizeof c.pass) == 0;
            }
        }
    } else if (modus && !strcmp(modus, "lan")) {
        strcpy(c.modus, "lan");
        c.dhcp = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "dhcp"));
        gueltig = 1;
        if (!c.dhcp) {
            const char *f[4] = { text(o, "ip"), text(o, "maske"), text(o, "gateway"), text(o, "dns") };
            char *z[4] = { c.ip, c.maske, c.gateway, c.dns };
            for (int i = 0; i < 4; i++) {
                if (i == 3 && (!f[3] || !*f[3])) continue;   /* DNS darf fehlen */
                if (!ip_ok(f[i])) { gueltig = 0; break; }
                strcpy(z[i], f[i]);
            }
        }
    }
    rumpf_frei(o);
    if (!gueltig) {
        sodium_memzero(&c, sizeof c);
        return fehler(req, "400 Bad Request", "ungueltig");
    }
    if (s_test == TEST_LAEUFT) {
        sodium_memzero(&c, sizeof c);
        return fehler(req, "409 Conflict", "test_laeuft");
    }
    s_test_cfg = c;
    sodium_memzero(&c, sizeof c);
    s_getestet_ok = 0;
    s_test = TEST_LAEUFT;
    if (xTaskCreate(test_task, "fm_nettest", 4096, NULL, 5, NULL) != pdPASS) {
        s_test = TEST_KEINER;
        sodium_memzero(&s_test_cfg, sizeof s_test_cfg);
        return fehler(req, "500 Internal Server Error", "kein_speicher");
    }
    cJSON *a = cJSON_CreateObject();
    cJSON_AddBoolToObject(a, "laeuft", 1);
    return ok(req, a);
}

static esp_err_t h_netz_test_ergebnis(httpd_req_t *req)
{
    cJSON *a = cJSON_CreateObject();
    static const char *namen[] = { "keiner", "laeuft", "ok", "fehler" };
    cJSON_AddStringToObject(a, "zustand", namen[s_test]);
    if (s_test == TEST_OK) {
        char m[40];
        snprintf(m, sizeof m, "%s.local", fm_net_mdns_name());
        cJSON_AddStringToObject(a, "ip", s_test_ip);
        cJSON_AddStringToObject(a, "mdns", m);
    } else if (s_test == TEST_FEHLER) {
        cJSON_AddStringToObject(a, "fehler", s_test_fehler);
    }
    return ok(req, a);
}

static esp_err_t h_netz_uebernehmen(httpd_req_t *req)
{
    if (!einrichtung_offen()) return fehler(req, "403 Forbidden", "nicht_im_einrichtungsmodus");
    if (!s_getestet_ok) return fehler(req, "409 Conflict", "nicht_getestet");
    /* Wie beim Test: nach der Einrichtung nur mit Admin-Passwort (Spec 4.2). */
    if (fm_state_stufe() != FM_S1 && !sitzung_ok(req)) {
        if (!ueber_ap(req)) return fehler(req, "401 Unauthorized", "anmeldung_noetig");
        cJSON *o = rumpf(req);
        if (!o) return ESP_OK;
        cJSON *in = ap_box_oeffnen(req, o);
        rumpf_frei(o);
        if (!in) return ESP_OK;
        geheim_loeschen(in, "admin");
        rumpf_frei(in);
    }
    fm_netprobe_abbrechen();   /* ueber den Taster uebernommen: keine Probe mehr, kein Rueckfall */
    int rc = fm_nvs_netz_schreiben(&s_getestet);
    sodium_memzero(&s_getestet, sizeof s_getestet);
    s_getestet_ok = 0;
    if (rc != 0) return fehler(req, "500 Internal Server Error", "nvs");
    ESP_LOGI(TAG, "Netz uebernommen - Neustart");
    esp_err_t e = ok(req, NULL);
    neustart_bald();
    return e;
}

static esp_err_t h_admin(httpd_req_t *req)
{
    if (fm_state_stufe() != FM_S2 || fm_auth_admin_gesetzt()) return fehler(req, "409 Conflict", "admin_schon_gesetzt");
    if (ueber_ap(req)) return fehler(req, "403 Forbidden", "nicht_ueber_einrichtungs_wlan");
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    const char *pw = text(o, "passwort");
    int rc = fm_auth_admin_setzen(pw);
    rumpf_frei(o);
    if (rc != 0) return fehler(req, "400 Bad Request", "zu_kurz");
    fm_auth_sitzung_neu(req);
    return ok(req, NULL);
}

static esp_err_t h_anmelden(httpd_req_t *req)
{
    if (!fm_auth_admin_gesetzt()) return fehler(req, "409 Conflict", "kein_admin");
    if (ueber_ap(req)) return fehler(req, "403 Forbidden", "nicht_ueber_einrichtungs_wlan");
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    int r = fm_auth_pruefen(text(o, "passwort"));
    rumpf_frei(o);
    if (r == -2 || (r == 0 && fm_auth_sperre_s() > 0)) {
        cJSON *a = cJSON_CreateObject();
        cJSON_AddBoolToObject(a, "ok", 0);
        cJSON_AddStringToObject(a, "fehler", "gesperrt");
        cJSON_AddNumberToObject(a, "sekunden", fm_auth_sperre_s());
        return senden(req, "429 Too Many Requests", a);
    }
    if (r != 1) return fehler(req, "403 Forbidden", "falsch");
    fm_auth_sitzung_neu(req);
    return ok(req, NULL);
}

static esp_err_t h_abmelden(httpd_req_t *req)
{
    fm_auth_abmelden(req);
    return ok(req, NULL);
}

#if CONFIG_FM_DEV_OTA
/* Entwicklung: Netzausfall simulieren (WLAN trennen bzw. LAN-Treiber anhalten;
 * Durchstich ohne Router-Zugriff). Die Antwort geht vor dem Trennen hinaus. */
static int s_pause_s;

static void pause_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(500));
    fm_net_dev_pause(s_pause_s);
    vTaskDelete(NULL);
}

static esp_err_t h_dev_netzpause(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    const cJSON *n = cJSON_GetObjectItemCaseSensitive(o, "s");
    int s = cJSON_IsNumber(n) ? n->valueint : 0;
    rumpf_frei(o);
    if (s < 10 || s > 1800) return fehler(req, "400 Bad Request", "ungueltig");
    s_pause_s = s;
    if (xTaskCreate(pause_task, "fm_pause", 4096, NULL, 5, NULL) != pdPASS) return fehler(req, "500 Internal Server Error", "kein_speicher");
    cJSON *a = cJSON_CreateObject();
    cJSON_AddNumberToObject(a, "s", s);
    return ok(req, a);
}

/* Nur Entwicklungs-Builds: absichtlicher Absturz nach der Antwort, um die
 * Absturz-Aufzeichnung und die Meldung an den Server zu pruefen */
static void absturz_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(500));
    abort();
}

static esp_err_t h_dev_absturz(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    esp_err_t e = ok(req, NULL);
    xTaskCreate(absturz_task, "fm_absturz_test", 2048, NULL, 5, NULL);
    return e;
}

#endif

/* Passwort-Tresor (Spec P4a, 5.1): Zustimmung, Widerruf, Tresorschluessel
 * zuruecksetzen. Haken und Textversion prueft das Geraet. */
static esp_err_t h_tresor(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    const char *aktion = text(o, "aktion");
    const cJSON *hk = cJSON_GetObjectItemCaseSensitive(o, "haken"), *tv = cJSON_GetObjectItemCaseSensitive(o, "textversion");
    esp_err_t e;
    if (aktion && !strcmp(aktion, "zustimmen")) {
        int r = fm_tresor_zustimmen(cJSON_IsNumber(hk) ? hk->valueint : 0, cJSON_IsNumber(tv) ? tv->valueint : 0);
        e = r == 0 ? ok(req, NULL) : r == -1 ? fehler(req, "400 Bad Request", "haken_fehlt") : fehler(req, "500 Internal Server Error", "speicher");
    } else if (aktion && !strcmp(aktion, "widerrufen")) {
        e = fm_tresor_widerruf() == 0 ? ok(req, NULL) : fehler(req, "500 Internal Server Error", "speicher");
    } else if (aktion && !strcmp(aktion, "zuruecksetzen")) {
        fm_tresor_pin_zuruecksetzen();
        e = ok(req, NULL);
    } else {
        e = fehler(req, "400 Bad Request", "aktion");
    }
    rumpf_frei(o);
    return e;
}

/* Fernwartungs-Passwort (Spec P4a, 5.6): als nacl.box, Ableitung von K im
 * Hintergrund; der Stand wird abgefragt. */
static esp_err_t h_fw_passwort(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    char pw[160];
    /* Aus der Fernwartung nur mit K verschluesselt (pass_k): den Box-Schluessel
     * reicht der Server durch (Spec P4b 15.3). Speichern beendet die Sitzung. */
    int offen;
    if (fm_auth_fern(req)) {
        const char *pk = text(o, "pass_k");
        offen = !cJSON_GetObjectItemCaseSensitive(o, "box") && pk && fm_rpc_pass_k_oeffnen(pk, pw, sizeof pw) == 0;
    } else {
        offen = fm_box_open(cJSON_GetObjectItemCaseSensitive(o, "box"), pw, sizeof pw) == 0;
    }
    rumpf_frei(o);
    int r = offen ? fm_tresor_passwort_starten(pw) : -1;
    sodium_memzero(pw, sizeof pw);
    if (r == -1) return fehler(req, "400 Bad Request", "ungueltig");
    if (r == -2) return fehler(req, "409 Conflict", "laeuft");
    if (r == -3) return fehler(req, "409 Conflict", "nicht_gekoppelt");
    if (r == -4) return fehler(req, "500 Internal Server Error", "speicher");
    cJSON *a = cJSON_CreateObject();
    cJSON_AddBoolToObject(a, "ok", 1);
    return senden(req, "202 Accepted", a);
}

/* Fernwartung (P4b): Riegel und laufende Sitzung */
static esp_err_t h_fernwartung(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *a = cJSON_CreateObject();
    fm_rpc_stand(a);
    return ok(req, a);
}

/* Admin-Passwort aendern (Spec P4b 14): nur angemeldet im Kundennetz, nie
 * ueber die Fernwartung. */
static esp_err_t h_admin_aendern(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    int r = fm_auth_admin_aendern(req, text(o, "alt"), text(o, "neu"));
    geheim_loeschen(o, "alt");
    geheim_loeschen(o, "neu");
    rumpf_frei(o);
    if (r == -2) {
        cJSON *a = cJSON_CreateObject();
        cJSON_AddBoolToObject(a, "ok", 0);
        cJSON_AddStringToObject(a, "fehler", "gesperrt");
        cJSON_AddNumberToObject(a, "sekunden", fm_auth_sperre_s());
        return senden(req, "429 Too Many Requests", a);
    }
    if (r == -1) return fehler(req, "400 Bad Request", "zu_kurz");
    if (r == 0) return fehler(req, "403 Forbidden", "falsch");
    if (r != 1) return fehler(req, "500 Internal Server Error", "speicher");
    ESP_LOGI(TAG, "Admin-Passwort geaendert");
    return ok(req, NULL);
}

/* Netzwerk im Betrieb (Spec P4b 14): neue Einstellungen gelten nach dem
 * Neustart auf Probe (fm_netprobe). WLAN-Passwort als pass_box wie in der
 * Einrichtung. */
static esp_err_t h_netz_lesen(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    fm_netcfg_t c;
    if (fm_nvs_netz_lesen(&c) != 0) memset(&c, 0, sizeof c);
    cJSON *a = fm_netz_json(&c);
    sodium_memzero(&c, sizeof c);
    if (!a) return fehler(req, "500 Internal Server Error", "kein_speicher");
    char ip[16] = "";
    if (fm_net_ip(ip, sizeof ip) == 0) cJSON_AddStringToObject(a, "ip_aktuell", ip);
    fm_netprobe_status(a);
    return ok(req, a);
}

static esp_err_t h_netz_setzen(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    /* Ein Neustart vor dem ersten Sync einer neuen Firmware rollte sie zurueck */
    if (fm_update_ausstehend()) return fehler(req, "409 Conflict", "update_ausstehend");
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    if (cJSON_GetObjectItemCaseSensitive(o, "pass")) {
        rumpf_frei(o);
        return fehler(req, "400 Bad Request", "klartext_abgelehnt");   /* nur verschluesselt als pass_box */
    }
    char pass[65];
    const cJSON *box = cJSON_GetObjectItemCaseSensitive(o, "pass_box");
    const char *pk = text(o, "pass_k");
    int fern = fm_auth_fern(req);
    /* In der Fernwartung nur pass_k: den oeffentlichen Schluessel fuer pass_box
     * reichte der Server durch und koennte ihn austauschen (Spec P4b 15.3) */
    if (fern && box) {
        rumpf_frei(o);
        return fehler(req, "400 Bad Request", "klartext_abgelehnt");
    }
    int mit_pass = fern ? pk != NULL : box != NULL;
    if (mit_pass && (fern ? fm_rpc_pass_k_oeffnen(pk, pass, sizeof pass) : fm_box_open(box, pass, sizeof pass)) != 0) {
        rumpf_frei(o);
        return fehler(req, "400 Bad Request", fern ? "pass_k" : "pass_box");
    }
    fm_netcfg_t alt, neu;
    char code[24];
    if (fm_nvs_netz_lesen(&alt) != 0) memset(&alt, 0, sizeof alt);
    int rc = fm_netz_aus_json(o, mit_pass ? pass : NULL, &alt, &neu, code, sizeof code);
    sodium_memzero(pass, sizeof pass);
    sodium_memzero(&alt, sizeof alt);
    rumpf_frei(o);
    if (rc == 0) rc = fm_netprobe_uebernehmen(&neu) == 0 ? 0 : -2;
    sodium_memzero(&neu, sizeof neu);
    if (rc == -2) return fehler(req, "500 Internal Server Error", "nvs");
    if (rc != 0) {
        cJSON *a = cJSON_CreateObject();
        cJSON_AddBoolToObject(a, "ok", 0);
        cJSON_AddStringToObject(a, "fehler", "ungueltig");
        cJSON_AddStringToObject(a, "feld", code);
        return senden(req, "400 Bad Request", a);
    }
    ESP_LOGW(TAG, "Neue Netzeinstellungen ueber die Seite%s - Neustart, Probezeit", fern ? " (Fernwartung)" : "");
    esp_err_t e = ok(req, NULL);
    neustart_seite(req);
    return e;
}

static esp_err_t h_fw_riegel(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    const cJSON *e = cJSON_GetObjectItemCaseSensitive(o, "erlaubt");
    int gueltig = cJSON_IsBool(e), erlaubt = cJSON_IsTrue(e);
    rumpf_frei(o);
    if (!gueltig) return fehler(req, "400 Bad Request", "ungueltig");
    int r = fm_rpc_riegel_setzen(erlaubt);
    if (r == -1) return fehler(req, "409 Conflict", "kein_passwort");
    if (r != 0) return fehler(req, "500 Internal Server Error", "speicher");
    cJSON *a = cJSON_CreateObject();
    fm_rpc_stand(a);
    return ok(req, a);
}

/* Konfigurationsmenue (Spec P4b, 13): Protokoll, Netz pruefen, Neustart -
 * dieselben Funktionen wie in der Fernwartung, ohne Sitzung */
static esp_err_t h_protokoll(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *a = fm_rpc_log_tail(8192);
    if (!a) return fehler(req, "500 Internal Server Error", "speicher");
    return ok(req, a);
}

static esp_err_t h_netzpruefung(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    int r = fm_rpc_netz_starten();
    if (r == -1) return fehler(req, "409 Conflict", "belegt");
    if (r != 0) return fehler(req, "500 Internal Server Error", "kein_speicher");
    cJSON *a = cJSON_CreateObject();
    cJSON_AddBoolToObject(a, "ok", 1);
    cJSON_AddBoolToObject(a, "laeuft", 1);
    return senden(req, "202 Accepted", a);
}

static esp_err_t h_netzpruefung_stand(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *a = cJSON_CreateObject();
    fm_rpc_netz_stand(a);
    return ok(req, a);
}

static esp_err_t h_neustart(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    ESP_LOGW(TAG, "Neustart ueber die Seite");
    esp_err_t e = ok(req, NULL);
    neustart_seite(req);
    return e;
}

static esp_err_t h_fw_passwort_stand(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *a = cJSON_CreateObject();
    fm_tresor_passwort_stand(a);
    return ok(req, a);
}

/* Firmware-Update durch den Admin (Spec 2026-10-11-esp32-p4b-fernwartung, 16).
 * Leerer Rumpf: derselbe Auftrag wie firmware_update aus der Partner-UI;
 * {"suchen":true}: nur nachsehen; {"paket":"<id>"}: Paket vom Server abholen
 * (Fernwartung, 16.3). */
static esp_err_t h_update(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    cJSON *o = rumpf(req);
    if (!o) return ESP_OK;
    const char *paket = text(o, "paket");
    int suchen = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "suchen"));
    if (suchen) {   /* nur nachsehen, auch waehrend eine neue Firmware unbestaetigt ist */
        rumpf_frei(o);
        return fm_update_suchen() ? ok(req, NULL) : fehler(req, "409 Conflict", "update_laeuft");
    }
    const char *sperre = fm_update_sperre();
    char r[48];
    int rc = sperre ? 0 : paket ? fm_update_paket_holen(paket) : fm_update_auftrag(NULL, r, sizeof r);
    rumpf_frei(o);
    if (sperre) return fehler(req, "409 Conflict", sperre);
    if (!rc) return fehler(req, "400 Bad Request", "ungueltig");
    ESP_LOGI(TAG, "Firmware-Update ueber die Seite%s", paket ? " (Paket vom Server)" : "");
    return ok(req, NULL);
}

/* Paket .sfw vor Ort (16.3): roher Rumpf, Kopf vor dem Schreiben geprueft.
 * Nicht in der Fernwartung - dort geht das Paket ueber den Server. */
static esp_err_t h_firmware(httpd_req_t *req)
{
    if (!angemeldet_im_kundennetz(req)) return ESP_OK;
    if (fm_auth_fern(req)) return fehler(req, "403 Forbidden", "fern_gesperrt");
    const char *sperre = fm_update_sperre();
    if (sperre) return fehler(req, "409 Conflict", sperre);
    if (req->content_len == 0 || req->content_len > FM_GW_MAX_GROESSE + FM_SFW_KOPF_MAX)
        return fehler(req, "413 Payload Too Large", "paket_form");
    fm_update_paket_t *p = fm_update_paket_neu();
    char *buf = malloc(4096);
    if (!p || !buf) {
        free(buf);
        fm_update_paket_frei(p);
        return fehler(req, p ? "500 Internal Server Error" : "409 Conflict", p ? "speicher" : "update_laeuft");
    }
    const char *grund = "upload";
    size_t rest = req->content_len;
    int gut = 1;
    while (gut && rest > 0) {
        int r = httpd_req_recv(req, buf, rest > 4096 ? 4096 : rest);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (r <= 0) { grund = "upload"; gut = 0; break; }
        rest -= (size_t)r;
        if (fm_update_paket_daten(p, (const uint8_t *)buf, (size_t)r, &grund) != 0) gut = 0;
    }
    free(buf);
    if (gut && fm_update_paket_ende(p, &grund) != 0) gut = 0;
    fm_update_paket_frei(p);
    if (!gut) return fehler(req, "400 Bad Request", grund);
    ESP_LOGW(TAG, "Firmwarepaket eingespielt - Neustart nach dem naechsten Sync");
    return ok(req, NULL);
}

/* ------------------------------------------------------------------ Start */

int fm_web_start(void)
{
    if (fm_box_init() != 0) ESP_LOGE(TAG, "Schluessel fuer verschluesselte Felder fehlt");
    httpd_handle_t srv = NULL;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 8192;
    cfg.max_uri_handlers = 40;
    cfg.lru_purge_enable = true;
    cfg.recv_wait_timeout = 30;   /* Uploads ueber schwaches WLAN */
    cfg.send_wait_timeout = 30;
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    if (httpd_start(&srv, &cfg) != ESP_OK) return -1;
    /* Die Fernwartung holt diese Seite ueber die Sitzung (Spec P4b 15.2) */
    const fm_rpc_datei_t dateien[] = {
        { "index.html", (const uint8_t *)index_html_start, (size_t)(index_html_end - index_html_start - 1) },
        { "app.js", (const uint8_t *)app_js_start, (size_t)(app_js_end - app_js_start - 1) },
        { "fwpw.js", (const uint8_t *)fwpw_start, (size_t)(fwpw_end - fwpw_start - 1) },
    };
    fm_rpc_dateien_setzen(dateien, 3);
    const httpd_uri_t routen[] = {
        { .uri = "/api/status",            .method = HTTP_GET,  .handler = h_status },
        { .uri = "/api/schluessel",        .method = HTTP_GET,  .handler = h_schluessel },
        { .uri = "/api/wlan/scan",         .method = HTTP_GET,  .handler = h_scan },
        { .uri = "/api/netz/test",         .method = HTTP_POST, .handler = h_netz_test },
        { .uri = "/api/netz/test",         .method = HTTP_GET,  .handler = h_netz_test_ergebnis },
        { .uri = "/api/netz/uebernehmen",  .method = HTTP_POST, .handler = h_netz_uebernehmen },
        { .uri = "/api/admin",             .method = HTTP_POST, .handler = h_admin },
        { .uri = "/api/admin/aendern",     .method = HTTP_POST, .handler = h_admin_aendern },
        { .uri = "/api/netz",              .method = HTTP_GET,  .handler = h_netz_lesen },
        { .uri = "/api/netz",              .method = HTTP_POST, .handler = h_netz_setzen },
        { .uri = "/api/anmelden",          .method = HTTP_POST, .handler = h_anmelden },
        { .uri = "/api/abmelden",          .method = HTTP_POST, .handler = h_abmelden },
        { .uri = "/api/geraet",            .method = HTTP_POST, .handler = h_geraet },
        { .uri = "/api/kopplung",          .method = HTTP_POST, .handler = h_kopplung },
        { .uri = "/api/kopplung",          .method = HTTP_GET,  .handler = h_kopplung_ergebnis },
        { .uri = "/api/miniserver",        .method = HTTP_GET,  .handler = h_ms_liste },
        { .uri = "/api/miniserver",        .method = HTTP_POST, .handler = h_ms_aendern },
        { .uri = "/api/miniserver/test",   .method = HTTP_POST, .handler = h_ms_test },
        { .uri = "/api/tresor",            .method = HTTP_POST, .handler = h_tresor },
        { .uri = "/api/fernwartung/passwort", .method = HTTP_POST, .handler = h_fw_passwort },
        { .uri = "/api/fernwartung/passwort", .method = HTTP_GET,  .handler = h_fw_passwort_stand },
        { .uri = "/api/fernwartung",          .method = HTTP_GET,  .handler = h_fernwartung },
        { .uri = "/api/fernwartung/riegel",   .method = HTTP_POST, .handler = h_fw_riegel },
        { .uri = "/api/protokoll",            .method = HTTP_GET,  .handler = h_protokoll },
        { .uri = "/api/netzpruefung",         .method = HTTP_POST, .handler = h_netzpruefung },
        { .uri = "/api/netzpruefung",         .method = HTTP_GET,  .handler = h_netzpruefung_stand },
        { .uri = "/api/neustart",             .method = HTTP_POST, .handler = h_neustart },
        { .uri = "/api/update",               .method = HTTP_POST, .handler = h_update },
        { .uri = "/api/firmware",             .method = HTTP_POST, .handler = h_firmware },
#if CONFIG_FM_DEV_OTA
        { .uri = "/api/dev/netzpause",     .method = HTTP_POST, .handler = h_dev_netzpause },
        { .uri = "/api/dev/absturz",       .method = HTTP_POST, .handler = h_dev_absturz },
#endif
        { .uri = "/app.js",                .method = HTTP_GET,  .handler = h_app },
        { .uri = "/nacl-fast.min.js",      .method = HTTP_GET,  .handler = h_nacl },
        { .uri = "/fwpw.js",               .method = HTTP_GET,  .handler = h_fwpw },
        { .uri = "/wortliste.js",          .method = HTTP_GET,  .handler = h_wortliste },
        { .uri = "/zxcvbn.js",             .method = HTTP_GET,  .handler = h_zxcvbn },
        { .uri = "/*",                     .method = HTTP_GET,  .handler = h_index },
    };
    for (size_t i = 0; i < sizeof routen / sizeof *routen; i++) httpd_register_uri_handler(srv, &routen[i]);
    return 0;
}
