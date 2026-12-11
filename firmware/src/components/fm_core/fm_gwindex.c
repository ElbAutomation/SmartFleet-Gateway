/* Versionsliste der Gateway-Firmware (Spec 2026-10-06-geraete-updates, 3.1):
 * Umschlag b64url(json).b64url(sig) wie fm-release und FM\Umschlag. Ein
 * einziger schlechter Eintrag verwirft die ganze Liste - wie
 * Manifest::versionsliste() am Server. */
#include "fm_gwindex.h"
#include "fm_b64.h"
#include "fm_ed.h"
#include "fm_version.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hex(const char *s, uint8_t out[32])
{
    if (!s || strlen(s) != 64) return 0;
    for (int i = 0; i < 32; i++) {
        unsigned v;
        if (sscanf(s + 2 * i, "%2x", &v) != 1) return 0;
        if (!((s[2*i] >= '0' && s[2*i] <= '9') || (s[2*i] >= 'a' && s[2*i] <= 'f'))) return 0;
        if (!((s[2*i+1] >= '0' && s[2*i+1] <= '9') || (s[2*i+1] >= 'a' && s[2*i+1] <= 'f'))) return 0;
        out[i] = (uint8_t)v;
    }
    return 1;
}

static int ganz(const cJSON *n) { return cJSON_IsNumber(n) && n->valuedouble == (double)(long long)n->valuedouble; }

int fm_gwindex_parse(const char *text, size_t len, const uint8_t pub[32], const char *chip,
                     fm_gw_eintrag_t *out, size_t cap, size_t *n)
{
    *n = 0;
    const char *punkt = memchr(text, '.', len);
    if (!punkt) return -1;
    size_t lb = (size_t)(punkt - text), ls = len - lb - 1;
    while (ls && (punkt[ls] == '\n' || punkt[ls] == '\r' || punkt[ls] == ' ')) ls--;
    uint8_t sig[64];
    char sigtxt[128];
    size_t sl = 0;
    if (ls >= sizeof sigtxt) return -1;
    memcpy(sigtxt, punkt + 1, ls);
    sigtxt[ls] = 0;
    if (fm_b64u_decode(sigtxt, sig, sizeof sig, &sl) || sl != 64) return -1;
    if (!fm_ed_verify(pub, (const uint8_t *)text, lb, sig)) return -1;
    char *b64 = malloc(lb + 1), *json = malloc(lb + 1);
    size_t jl = 0;
    int rc = -2;
    if (!b64 || !json) goto ende;
    memcpy(b64, text, lb);
    b64[lb] = 0;
    if (fm_b64u_decode(b64, (uint8_t *)json, lb, &jl)) goto ende;
    json[jl] = 0;
    cJSON *d = cJSON_Parse(json);
    const cJSON *l = cJSON_GetObjectItemCaseSensitive(d, "versionen"), *x;
    if (!cJSON_IsArray(l)) { cJSON_Delete(d); goto ende; }
    cJSON_ArrayForEach(x, l) {
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(x, "v"), *c = cJSON_GetObjectItemCaseSensitive(x, "chip"),
                    *f = cJSON_GetObjectItemCaseSensitive(x, "datei"), *g = cJSON_GetObjectItemCaseSensitive(x, "groesse"),
                    *h = cJSON_GetObjectItemCaseSensitive(x, "sha256"), *t = cJSON_GetObjectItemCaseSensitive(x, "datum");
        char soll[64];
        fm_gw_eintrag_t e;
        memset(&e, 0, sizeof e);
        if (!cJSON_IsString(v) || !fm_version_ok(v->valuestring) || strlen(v->valuestring) >= sizeof e.v
            || !cJSON_IsString(c) || (strcmp(c->valuestring, "esp32") && strcmp(c->valuestring, "esp32s3"))
            || !cJSON_IsString(f) || !ganz(g) || g->valuedouble <= 0 || g->valuedouble > FM_GW_MAX_GROESSE
            || !ganz(t) || t->valuedouble <= 0 || !cJSON_IsString(h) || !hex(h->valuestring, e.sha256)) {
            cJSON_Delete(d);
            *n = 0;
            goto ende;
        }
        snprintf(soll, sizeof soll, "smartfleet-gateway-%s-%s.bin", c->valuestring, v->valuestring);
        if (strcmp(f->valuestring, soll)) { cJSON_Delete(d); *n = 0; goto ende; }
        snprintf(e.v, sizeof e.v, "%s", v->valuestring);
        snprintf(e.chip, sizeof e.chip, "%s", c->valuestring);
        snprintf(e.datei, sizeof e.datei, "%s", soll);
        e.groesse = (size_t)g->valuedouble;
        e.datum = (long long)t->valuedouble;
        if (chip && strcmp(e.chip, chip)) continue;
        if (*n < cap) { out[(*n)++] = e; continue; }
        /* voll: den aeltesten Eintrag ersetzen, wenn dieser neuer ist */
        size_t alt = 0;
        for (size_t i = 1; i < *n; i++)
            if (fm_version_cmp(out[i].v, out[alt].v) < 0) alt = i;
        if (cap && fm_version_cmp(e.v, out[alt].v) > 0) out[alt] = e;
    }
    cJSON_Delete(d);
    rc = 0;
ende:
    free(b64);
    free(json);
    return rc;
}

const fm_gw_eintrag_t *fm_gwindex_kandidat(const fm_gw_eintrag_t *e, size_t n, const char *chip,
                                           const char *laufend, const char *ziel, const char *gesperrt)
{
    const fm_gw_eintrag_t *best = NULL;
    for (size_t i = 0; i < n; i++) {
        if (strcmp(e[i].chip, chip) || fm_version_cmp(e[i].v, laufend) <= 0) continue;
        if (ziel) { if (!strcmp(e[i].v, ziel)) return &e[i]; continue; }
        if (gesperrt && !strcmp(e[i].v, gesperrt)) continue;
        if (!best || fm_version_cmp(e[i].v, best->v) > 0) best = &e[i];
    }
    return best;
}

const fm_gw_eintrag_t *fm_gwindex_wahl(const fm_gw_eintrag_t *e, size_t n, const char *chip, const char *laufend,
                                       int auftrag, const char *ziel, const char *gesperrt)
{
    return fm_gwindex_kandidat(e, n, chip, laufend, auftrag && ziel && ziel[0] ? ziel : NULL, auftrag ? NULL : gesperrt);
}

long long fm_fenster_tag(int von, int bis, long long t)
{
    long long tag = t / 86400;
    int m = (int)((t % 86400) / 60);
    return (von > bis && m < bis) ? tag - 1 : tag;
}

int fm_fenster_enthaelt(int von, int bis, int m)
{
    return von <= bis ? (m >= von && m < bis) : (m >= von || m < bis);
}
