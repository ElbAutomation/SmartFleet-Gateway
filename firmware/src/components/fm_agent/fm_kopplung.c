#include "fm_kopplung.h"
#include "fm_b64.h"
#include "fm_cert.h"
#include "fm_code.h"
#include "fm_ed.h"
#include "fm_http.h"
#include "fm_nvs.h"
#include "fm_tresor_geraet.h"
#include "esp_log.h"
#include "esp_random.h"
#include "sodium.h"
#include "sdkconfig.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static const char *TAG = "fm_kopplung";

int fm_gekoppelt(void)
{
    char s[100];
    return fm_nvs_get_str("site", s, sizeof s) == 0 && s[0];
}

int fm_kopplung_laden(fm_kopplung_t *k)
{
    uint8_t seed[32], l = 0;
    char srv[64];
    size_t n = 0, m = 0;
    memset(k, 0, sizeof *k);
    if (fm_nvs_get_str("site", k->site, sizeof k->site) || fm_nvs_get_str("server", k->server, sizeof k->server)
        || fm_nvs_get_blob("seed", seed, sizeof seed, &n) || n != sizeof seed
        || fm_nvs_get_str("srvpub", srv, sizeof srv)) return -1;
    fm_nvs_get_str("pfad", k->pfad, sizeof k->pfad);
    fm_nvs_get_str("partner", k->partner, sizeof k->partner);
    if (fm_nvs_get_u8("l", &l) == 0) k->lb = l;
    int rc = fm_ed_keypair_from_seed(seed, k->pub, k->sk);
    sodium_memzero(seed, sizeof seed);
    if (rc || fm_b64u_decode(srv, k->srvpub, sizeof k->srvpub, &m) || m != 32) return -1;
    return 0;
}

static int fehler_setzen(char *f, size_t cap, const char *code)
{
    snprintf(f, cap, "%s", code);
    return -1;
}

int fm_enroll(const char *code, const char *name, cJSON *ergebnis, char *fehler, size_t cap)
{
    fm_code_t c;
    char err[160];
    if (fm_code_parse(code, 0, &c, err, sizeof err) != 0) {
        ESP_LOGW(TAG, "Bereitstellungscode: %s", err);
        return fehler_setzen(fehler, cap, "code_ungueltig");
    }
    long long now = (long long)time(NULL);
    if (now < 1700000000LL) return fehler_setzen(fehler, cap, "uhrzeit");   /* SNTP noch nicht durch */

    /* 1. Schluesselpaar - der private Schluessel verlaesst das Geraet nie */
    uint8_t seed[32], pub[32], sk[64];
    esp_fill_random(seed, sizeof seed);
    fm_ed_keypair_from_seed(seed, pub, sk);
    char pub_b64[64];
    fm_b64u_encode(pub, sizeof pub, pub_b64, sizeof pub_b64);

    /* 2. Serverkette: gegen die eingebaute Wurzel UND den Fingerprint */
    char url[300];
    fm_http_antwort_t a;
    int tls = !c.lb;
    snprintf(url, sizeof url, "%s/api/hello.php", c.url);
    if (fm_http_get(url, NULL, NULL, tls, 16384, &a) != 0 || a.status != 200) {
        ESP_LOGW(TAG, "hello: HTTP %d", a.status);
        fm_http_frei(&a);
        sodium_memzero(seed, sizeof seed); sodium_memzero(sk, sizeof sk);
        return fehler_setzen(fehler, cap, "hello");
    }
    cJSON *hello = cJSON_Parse(a.body);
    fm_http_frei(&a);
    const cJSON *hc = cJSON_GetObjectItemCaseSensitive(hello, "chain");
    /* Vertrauensanker ist allein der Fingerabdruck der CA im Code: erst er,
     * damit "fingerprint" als eigener Grund gemeldet wird, dann die Kette. */
    char fp[64];
    if (!cJSON_IsString(hc) || fm_cert_ca_fingerprint(hc->valuestring, fp, sizeof fp) != 0 || strcmp(fp, c.fp) != 0) {
        ESP_LOGW(TAG, "Fingerprint der Partner-CA passt nicht zum Code - Abbruch, ohne dass der Token gesendet wurde");
        cJSON_Delete(hello);
        sodium_memzero(seed, sizeof seed); sodium_memzero(sk, sizeof sk);
        return fehler_setzen(fehler, cap, "fingerprint");
    }
    fm_cert_t srv_leaf;
    if (fm_cert_verify_chain(hc->valuestring, "srv", NULL, now, c.fp, &srv_leaf, err, sizeof err) != 0) {
        ESP_LOGW(TAG, "Serverkette ungueltig: %s", err);
        cJSON_Delete(hello);
        sodium_memzero(seed, sizeof seed); sodium_memzero(sk, sizeof sk);
        return fehler_setzen(fehler, cap, "kette");
    }
    cJSON_Delete(hello);

    /* 3. Selbstsignierte Anforderung (Schluessel kanonisch sortiert wie im Plugin) */
    char msg[400], selfsig[100];
    uint8_t sig[64];
    snprintf(msg, sizeof msg, "enroll\n%s\n%s\n%lld", c.token, pub_b64, now);
    fm_ed_sign(sk, (const uint8_t *)msg, strlen(msg), sig);
    fm_b64u_encode(sig, sizeof sig, selfsig, sizeof selfsig);
    cJSON *req = cJSON_CreateObject();
    cJSON *ag = cJSON_AddObjectToObject(req, "agent");
    cJSON_AddStringToObject(ag, "chip", CONFIG_IDF_TARGET);
    cJSON_AddStringToObject(ag, "fw", CONFIG_FM_FW_VERSION);
    cJSON_AddStringToObject(ag, "typ", "esp32");
    cJSON_AddStringToObject(req, "name", name && *name ? name : "SmartFleet-Gateway");
    cJSON_AddStringToObject(req, "pub", pub_b64);
    cJSON_AddStringToObject(req, "selfsig", selfsig);
    cJSON_AddStringToObject(req, "token", c.token);
    cJSON_AddNumberToObject(req, "ts", (double)now);
    cJSON_AddNumberToObject(req, "v", 1);
    char *body = cJSON_PrintUnformatted(req);
    cJSON_Delete(req);
    snprintf(url, sizeof url, "%s/api/enroll.php", c.url);
    int rc = body ? fm_http_post_json(url, body, strlen(body), NULL, tls, 32768, &a) : -1;
    cJSON_free(body);
    sodium_memzero(&c.token, sizeof c.token);
    if (rc != 0 || a.status != 200) {
        ESP_LOGW(TAG, "enroll: HTTP %d %s", a.status, a.body ? a.body : "");
        cJSON *srv = a.body ? cJSON_Parse(a.body) : NULL;
        const cJSON *ef = cJSON_GetObjectItemCaseSensitive(srv, "error");
        if (cJSON_IsString(ef)) cJSON_AddStringToObject(ergebnis, "server_fehler", ef->valuestring);
        cJSON_AddNumberToObject(ergebnis, "http", a.status);
        cJSON_Delete(srv);
        fm_http_frei(&a);
        sodium_memzero(seed, sizeof seed); sodium_memzero(sk, sizeof sk);
        return fehler_setzen(fehler, cap, "enroll");
    }
    cJSON *ans = cJSON_Parse(a.body);
    fm_http_frei(&a);
    const cJSON *st = cJSON_GetObjectItemCaseSensitive(ans, "status");
    const cJSON *site = cJSON_GetObjectItemCaseSensitive(ans, "site");
    const cJSON *chain = cJSON_GetObjectItemCaseSensitive(ans, "chain");
    int ergebnis_rc = 0;
    const char *f = NULL;
    fm_cert_t leaf;
    char sfp[64];
    if (!cJSON_IsString(st) || strcmp(st->valuestring, "issued")) f = "status";
    else if (!cJSON_IsString(site) || !cJSON_IsString(chain)) f = "zertifikat";
    /* Auch die Kette des Standorts muss von der Partner-CA aus dem Code
     * stammen, nicht nur die Serverkette (Review P1a) */
    else if (fm_cert_ca_fingerprint(chain->valuestring, sfp, sizeof sfp) != 0 || strcmp(sfp, c.fp) != 0) f = "fingerprint";
    else if (fm_cert_verify_chain(chain->valuestring, "site", site->valuestring, now, c.fp,
                                  &leaf, err, sizeof err) != 0) f = "zertifikat";
    else if (strcmp(leaf.pub, pub_b64) != 0) f = "fremder_schluessel";
    if (f) {
        ESP_LOGW(TAG, "Kopplung abgebrochen: %s %s", f, err);
        cJSON_Delete(ans);
        sodium_memzero(seed, sizeof seed); sodium_memzero(sk, sizeof sk);
        return fehler_setzen(fehler, cap, f);
    }
    /* 4. Ablegen - erst jetzt, nach bestandener Pruefung */
    char pfad[128];
    fm_path_prefix(c.url, pfad, sizeof pfad);
    const cJSON *nm = cJSON_GetObjectItemCaseSensitive(ans, "name");
    const cJSON *pn = cJSON_GetObjectItemCaseSensitive(ans, "partner_name");
    /* Partnername wie fm_enroll.pl: ohne partner_name die Kennung der CA */
    char partner[128] = "";
    const char *tilde = strchr(chain->valuestring, '~');
    fm_cert_t ca;
    if (cJSON_IsString(pn) && pn->valuestring[0]) snprintf(partner, sizeof partner, "%s", pn->valuestring);
    else if (tilde && fm_cert_decode(tilde + 1, strlen(tilde + 1), &ca, err, sizeof err) == 0) snprintf(partner, sizeof partner, "%s", ca.sub);
    /* Die Schluessel einzeln, aber "site" zuerst geloescht und zuletzt
     * geschrieben: fm_gekoppelt() und fm_kopplung_laden() haengen daran. Faellt
     * der Strom dazwischen aus, ist das Gateway ungekoppelt, nie halb mit alten
     * und neuen Werten (Review P1a). */
    if (fm_nvs_erase_key("site") || fm_nvs_set_blob("seed", seed, sizeof seed)
        || fm_nvs_set_str("server", c.url) || fm_nvs_set_str("pfad", pfad) || fm_nvs_set_u8("l", (uint8_t)c.lb)
        || fm_nvs_set_str("srvpub", srv_leaf.pub) || fm_nvs_set_str("chain", chain->valuestring)
        || fm_nvs_set_str("partner", partner)
        || fm_nvs_set_str("sname", cJSON_IsString(nm) ? nm->valuestring : "")
        || fm_nvs_set_str("site", site->valuestring)) {
        ergebnis_rc = -1;
        f = "nvs";
    }
    sodium_memzero(seed, sizeof seed);
    sodium_memzero(sk, sizeof sk);
    if (ergebnis_rc == 0) {
        cJSON_AddStringToObject(ergebnis, "site", site->valuestring);
        if (cJSON_IsString(nm)) cJSON_AddStringToObject(ergebnis, "name", nm->valuestring);
        if (partner[0]) cJSON_AddStringToObject(ergebnis, "partner", partner);
        ESP_LOGI(TAG, "Gekoppelt als %s", site->valuestring);
        fm_tresor_neu_gekoppelt();   /* Tresor gilt nur fuer die alte Kopplung (P4a, Review M6) */
    }
    cJSON_Delete(ans);
    return ergebnis_rc == 0 ? 0 : fehler_setzen(fehler, cap, f);
}
