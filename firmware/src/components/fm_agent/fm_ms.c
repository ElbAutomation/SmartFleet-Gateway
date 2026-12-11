#include "fm_ms.h"
#include "fm_http.h"
#include "fm_nvs.h"
#include "fm_catalog.h"
#include "sodium.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void schluessel(int msno, char *k, size_t cap)
{
    snprintf(k, cap, "ms%d", msno);
}

static void feld(const cJSON *o, const char *k, char *z, size_t cap)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    z[0] = 0;
    if (cJSON_IsString(v) && strlen(v->valuestring) < cap) strcpy(z, v->valuestring);
}

int fm_ms_laden(fm_ms_t ms[FM_MS_MAX])
{
    int n = 0;
    memset(ms, 0, sizeof(fm_ms_t) * FM_MS_MAX);
    for (int i = 0; i < FM_MS_MAX; i++) {
        char k[8], buf[512];
        schluessel(i + 1, k, sizeof k);
        if (fm_nvs_get_str(k, buf, sizeof buf) != 0) continue;
        cJSON *o = cJSON_Parse(buf);
        sodium_memzero(buf, sizeof buf);
        if (!cJSON_IsObject(o)) { cJSON_Delete(o); continue; }
        fm_ms_t *m = &ms[i];
        feld(o, "name", m->name, sizeof m->name);
        feld(o, "ip", m->ip, sizeof m->ip);
        feld(o, "user", m->user, sizeof m->user);
        feld(o, "pass", m->pass, sizeof m->pass);
        const cJSON *p = cJSON_GetObjectItemCaseSensitive(o, "port");
        const cJSON *ps = cJSON_GetObjectItemCaseSensitive(o, "port_https");
        m->port = cJSON_IsNumber(p) ? p->valueint : 80;
        m->port_https = cJSON_IsNumber(ps) ? ps->valueint : 443;
        m->https = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "https"));
        m->belegt = m->ip[0] != 0;
        n += m->belegt;
        cJSON_Delete(o);
    }
    return n;
}

int fm_ms_ip_privat(const char *ip)
{
    unsigned a, b, c, d;
    char rest;
    if (!ip || sscanf(ip, "%u.%u.%u.%u%c", &a, &b, &c, &d, &rest) != 4) return 0;
    if (a > 255 || b > 255 || c > 255 || d > 255) return 0;
    return a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168);
}

int fm_ms_speichern(int msno, const fm_ms_t *m, char *fehler, size_t cap)
{
    if (msno < 1 || msno > FM_MS_MAX) { snprintf(fehler, cap, "nummer"); return -1; }
    if (!fm_ms_ip_privat(m->ip)) { snprintf(fehler, cap, "ip_nicht_privat"); return -1; }
    if (m->port < 1 || m->port > 65535 || m->port_https < 1 || m->port_https > 65535) { snprintf(fehler, cap, "port"); return -1; }
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "name", m->name);
    cJSON_AddStringToObject(o, "ip", m->ip);
    cJSON_AddNumberToObject(o, "port", m->port);
    cJSON_AddNumberToObject(o, "port_https", m->port_https);
    cJSON_AddBoolToObject(o, "https", m->https);
    cJSON_AddStringToObject(o, "user", m->user);
    cJSON_AddStringToObject(o, "pass", m->pass);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    char k[8];
    schluessel(msno, k, sizeof k);
    int rc = s ? fm_nvs_set_str(k, s) : -1;
    if (s) { sodium_memzero(s, strlen(s)); cJSON_free(s); }
    if (rc != 0) snprintf(fehler, cap, "nvs");
    return rc;
}

int fm_ms_loeschen(int msno)
{
    char k[8];
    if (msno < 1 || msno > FM_MS_MAX) return -1;
    schluessel(msno, k, sizeof k);
    return fm_nvs_erase_key(k);
}

void fm_ms_basis(const fm_ms_t *m, char *out, size_t cap)
{
    snprintf(out, cap, "%s://%s:%d", m->https ? "https" : "http", m->ip, m->https ? m->port_https : m->port);
}

int fm_ms_admin(const fm_http_antwort_t *a)
{
    if (a->status != 200) return 0;
    cJSON *j = cJSON_ParseWithLength(a->body, a->len);
    const cJSON *code = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "LL"), "Code");
    int admin = cJSON_IsString(code) ? !strcmp(code->valuestring, "200") : (cJSON_IsNumber(code) && code->valueint == 200);
    cJSON_Delete(j);
    return admin;
}

void fm_ms_test(const fm_ms_t *m, cJSON *e)
{
    char url[96], basis[64], wert[64];
    fm_http_antwort_t a;
    fm_ms_basis(m, basis, sizeof basis);
    snprintf(url, sizeof url, "%s/jdev/cfg/version", basis);
    fm_http_get(url, m->user, m->pass, 0, 4096, &a);
    cJSON_AddNumberToObject(e, "status", a.status);
    cJSON_AddBoolToObject(e, "erreichbar", a.status != 0);
    /* Der Miniserver der Testmaschine leitet HTTP per 308 auf HTTPS um. */
    int umleitung = (a.status == 301 || a.status == 302 || a.status == 307 || a.status == 308)
                    && !strncmp(a.location, "https://", 8);
    cJSON_AddBoolToObject(e, "umleitung_https", umleitung);
    cJSON_AddBoolToObject(e, "anmeldung", a.status == 200);
    int angemeldet = a.status == 200;
    if (angemeldet && fm_ll_value(a.body, wert, sizeof wert)) cJSON_AddStringToObject(e, "firmware", wert);
    fm_http_frei(&a);
    if (!angemeldet) return;
    /* Admin-Rechte wie der LoxBerry (ajax-check-miniserver.cgi): dev/cfg/ip
     * beantwortet der Miniserver nur einem Admin mit Code 200. */
    snprintf(url, sizeof url, "%s/jdev/cfg/ip", basis);
    fm_http_get(url, m->user, m->pass, 0, 4096, &a);
    cJSON_AddBoolToObject(e, "admin", fm_ms_admin(&a));
    fm_http_frei(&a);
}
