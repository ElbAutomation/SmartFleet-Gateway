#include "fm_code.h"
#include "fm_b64.h"
#include "cJSON.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fehler(char *err, size_t cap, const char *fmt, ...)
{
    if (err && cap) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(err, cap, fmt, ap);
        va_end(ap);
    }
    return -1;
}

static int feld(const cJSON *p, const char *k, char *ziel, size_t cap)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(p, k);
    if (!cJSON_IsString(v) || !*v->valuestring || strlen(v->valuestring) >= cap) return -1;
    strcpy(ziel, v->valuestring);
    return 0;
}

int fm_code_parse(const char *code, int allow_http, fm_code_t *out, char *err, size_t errcap)
{
    if (!code || !*code) return fehler(err, errcap, "leerer Bereitstellungscode");
    size_t len = strlen(code);
    char *c = malloc(len + 1);
    if (!c) return fehler(err, errcap, "kein Speicher");
    size_t n = 0;
    for (size_t i = 0; i < len; i++) if (!isspace((unsigned char)code[i])) c[n++] = code[i];
    c[n] = 0;
    if (strncmp(c, "FM1-", 4) != 0) { free(c); return fehler(err, errcap, "Bereitstellungscode beginnt nicht mit FM1-"); }
    uint8_t *json = malloc(n + 1);
    size_t jl = 0;
    if (!json || fm_b64u_decode(c + 4, json, n, &jl) != 0) {
        free(c); free(json);
        return fehler(err, errcap, "Bereitstellungscode ist kein gueltiges base64url");
    }
    free(c);
    cJSON *p = cJSON_ParseWithLength((const char *)json, jl);
    free(json);
    if (!cJSON_IsObject(p)) { cJSON_Delete(p); return fehler(err, errcap, "Bereitstellungscode enthaelt kein gueltiges JSON"); }
    fm_code_t r;
    memset(&r, 0, sizeof r);
    static const char *namen[] = { "u", "t", "f" };
    char *ziele[] = { r.url, r.token, r.fp };
    size_t caps[] = { sizeof r.url, sizeof r.token, sizeof r.fp };
    for (int i = 0; i < 3; i++) {
        if (feld(p, namen[i], ziele[i], caps[i]) != 0) {
            cJSON_Delete(p);
            return fehler(err, errcap, "Bereitstellungscode ist unvollstaendig (Feld %s fehlt)", namen[i]);
        }
    }
    const cJSON *l = cJSON_GetObjectItemCaseSensitive(p, "l");
    r.lb = (cJSON_IsTrue(l) || (cJSON_IsNumber(l) && l->valuedouble != 0)
            || (cJSON_IsString(l) && *l->valuestring && strcmp(l->valuestring, "0"))) ? 1 : 0;
    cJSON_Delete(p);
    if (strncmp(r.url, "https://", 8) != 0 && !allow_http) return fehler(err, errcap, "nur https ist zulaessig");
    if (out) *out = r;
    return 0;
}

void fm_path_prefix(const char *url, char *out, size_t cap)
{
    if (!out || !cap) return;
    out[0] = 0;
    if (!url) return;
    const char *s = strstr(url, "://");
    if (!s) return;
    const char *pfad = strchr(s + 3, '/');
    if (!pfad) return;
    size_t n = strlen(pfad);
    while (n > 0 && pfad[n - 1] == '/') n--;
    if (n >= cap) n = cap - 1;
    memcpy(out, pfad, n);
    out[n] = 0;
}
