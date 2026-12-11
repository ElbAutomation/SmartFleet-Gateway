#include "fm_nvs.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "cJSON.h"
#include <string.h>

#define NS "fm"

int fm_nvs_init(void)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        e = nvs_flash_init();
    }
    return e == ESP_OK ? 0 : -1;
}

static int oeffnen(nvs_open_mode_t m, nvs_handle_t *h)
{
    return nvs_open(NS, m, h) == ESP_OK ? 0 : -1;
}

int fm_nvs_get_str(const char *key, char *out, size_t cap)
{
    nvs_handle_t h;
    if (oeffnen(NVS_READONLY, &h)) return -1;
    size_t n = cap;
    esp_err_t e = nvs_get_str(h, key, out, &n);
    nvs_close(h);
    return e == ESP_OK ? 0 : -1;
}

int fm_nvs_set_str(const char *key, const char *val)
{
    nvs_handle_t h;
    if (oeffnen(NVS_READWRITE, &h)) return -1;
    esp_err_t e = nvs_set_str(h, key, val);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    return e == ESP_OK ? 0 : -1;
}

int fm_nvs_get_blob(const char *key, void *out, size_t cap, size_t *len)
{
    nvs_handle_t h;
    if (oeffnen(NVS_READONLY, &h)) return -1;
    size_t n = cap;
    esp_err_t e = nvs_get_blob(h, key, out, &n);
    nvs_close(h);
    if (e == ESP_ERR_NVS_NOT_FOUND) return -1;
    if (e != ESP_OK) return -2;   /* vorhanden, aber nicht lesbar (Tresor: defekt statt "fehlt") */
    if (len) *len = n;
    return 0;
}

int fm_nvs_set_blob(const char *key, const void *val, size_t len)
{
    nvs_handle_t h;
    if (oeffnen(NVS_READWRITE, &h)) return -1;
    esp_err_t e = nvs_set_blob(h, key, val, len);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    return e == ESP_OK ? 0 : -1;
}

int fm_nvs_get_u8(const char *key, uint8_t *out)
{
    nvs_handle_t h;
    if (oeffnen(NVS_READONLY, &h)) return -1;
    esp_err_t e = nvs_get_u8(h, key, out);
    nvs_close(h);
    return e == ESP_OK ? 0 : -1;
}

int fm_nvs_set_u8(const char *key, uint8_t val)
{
    nvs_handle_t h;
    if (oeffnen(NVS_READWRITE, &h)) return -1;
    esp_err_t e = nvs_set_u8(h, key, val);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    return e == ESP_OK ? 0 : -1;
}

int fm_nvs_erase_key(const char *key)
{
    nvs_handle_t h;
    if (oeffnen(NVS_READWRITE, &h)) return -1;
    esp_err_t e = nvs_erase_key(h, key);
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    return (e == ESP_OK || e == ESP_ERR_NVS_NOT_FOUND) ? 0 : -1;
}

static void feld(const cJSON *o, const char *k, char *ziel, size_t cap)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    ziel[0] = 0;
    if (cJSON_IsString(v) && strlen(v->valuestring) < cap) strcpy(ziel, v->valuestring);
}

int fm_nvs_netz_lesen(fm_netcfg_t *c)
{
    char buf[400];
    if (fm_nvs_get_str("netz", buf, sizeof buf)) return -1;
    cJSON *o = cJSON_Parse(buf);
    if (!cJSON_IsObject(o)) { cJSON_Delete(o); return -1; }
    memset(c, 0, sizeof *c);
    feld(o, "modus", c->modus, sizeof c->modus);
    feld(o, "ssid", c->ssid, sizeof c->ssid);
    feld(o, "pass", c->pass, sizeof c->pass);
    feld(o, "ip", c->ip, sizeof c->ip);
    feld(o, "maske", c->maske, sizeof c->maske);
    feld(o, "gateway", c->gateway, sizeof c->gateway);
    feld(o, "dns", c->dns, sizeof c->dns);
    c->dhcp = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "dhcp"));
    cJSON_Delete(o);
    return (strcmp(c->modus, "wlan") && strcmp(c->modus, "lan")) ? -1 : 0;
}

int fm_nvs_netz_schreiben(const fm_netcfg_t *c)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "modus", c->modus);
    cJSON_AddStringToObject(o, "ssid", c->ssid);
    cJSON_AddStringToObject(o, "pass", c->pass);
    cJSON_AddBoolToObject(o, "dhcp", c->dhcp);
    cJSON_AddStringToObject(o, "ip", c->ip);
    cJSON_AddStringToObject(o, "maske", c->maske);
    cJSON_AddStringToObject(o, "gateway", c->gateway);
    cJSON_AddStringToObject(o, "dns", c->dns);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    int rc = s ? fm_nvs_set_str("netz", s) : -1;
    if (s) {
        memset(s, 0, strlen(s));   /* WLAN-Passwort nicht im Heap liegen lassen */
        cJSON_free(s);
    }
    return rc;
}

/* Probezeit (Spec 2026-10-11-esp32-p4b-fernwartung, 14). Reihenfolge so, dass
 * ein Stromausfall mittendrin nie eine neue Konfiguration ohne Probe
 * hinterlaesst: erst die alte sichern, dann die Probe anmelden, dann die neue. */
int fm_nvs_netz_probe(const fm_netcfg_t *neu)
{
    char alt[400];
    int rc = 0;
    if (fm_nvs_get_str("netz", alt, sizeof alt) == 0) rc = fm_nvs_set_str("netz_alt", alt);
    memset(alt, 0, sizeof alt);
    if (rc == 0) rc = fm_nvs_set_u8("n_probe", 1);
    if (rc == 0) rc = fm_nvs_netz_schreiben(neu);
    return rc;
}

int fm_nvs_netz_zurueck(void)
{
    char alt[400];
    int rc = 0;
    if (fm_nvs_get_str("netz_alt", alt, sizeof alt) == 0) rc = fm_nvs_set_str("netz", alt);
    memset(alt, 0, sizeof alt);
    if (rc == 0) fm_nvs_netz_probe_ende();
    return rc;
}

void fm_nvs_netz_probe_ende(void)
{
    fm_nvs_erase_key("netz_alt");
    fm_nvs_erase_key("n_probe");
}

void fm_nvs_alles_loeschen(void)
{
    nvs_flash_erase();
    nvs_flash_init();
}
