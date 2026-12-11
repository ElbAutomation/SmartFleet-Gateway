#include "fm_chartliste.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* \A[0-9]+\z auf den Wert, wie Perl ihn als Text sieht */
static int msno_von(const cJSON *v, int *m)
{
    if (cJSON_IsNumber(v)) {
        if (v->valuedouble < 0 || v->valuedouble > 1e9 || v->valuedouble != (double)(long)v->valuedouble) return 0;
        *m = (int)v->valuedouble;
        return 1;
    }
    if (!cJSON_IsString(v) || !*v->valuestring || strlen(v->valuestring) > 9) return 0;
    for (const char *p = v->valuestring; *p; p++) if (*p < '0' || *p > '9') return 0;
    *m = atoi(v->valuestring);
    return 1;
}

static int b_ok(const cJSON *v)
{
    if (!cJSON_IsString(v)) return 0;
    size_t l = strlen(v->valuestring);
    if (l < 1 || l > 64) return 0;
    for (const char *p = v->valuestring; *p; p++)
        if (!((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || *p == '-')) return 0;
    return 1;
}

static int typ_ok(const cJSON *v)
{
    if (!cJSON_IsString(v)) return 0;
    size_t l = strlen(v->valuestring);
    if (l < 1 || l > 80) return 0;
    for (const char *p = v->valuestring; *p; p++)
        if (!((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || *p == '_' || *p == ' ')) return 0;
    return 1;
}

int fm_cl_werte(const cJSON *arr, fm_cl_wert_t **out)
{
    *out = NULL;
    if (!cJSON_IsArray(arr)) return -1;
    int n = cJSON_GetArraySize(arr), k = 0;
    if (!n) return 0;
    fm_cl_wert_t *w = fm_gross_calloc((size_t)n * sizeof *w);
    if (!w) return -1;
    const cJSON *e;
    cJSON_ArrayForEach(e, arr) {
        const cJSON *o = cJSON_GetObjectItemCaseSensitive(e, "o"), *b = cJSON_GetObjectItemCaseSensitive(e, "b");
        int m;
        if (!cJSON_IsObject(e) || !msno_von(cJSON_GetObjectItemCaseSensitive(e, "msno"), &m) || !b_ok(b)
            || !cJSON_IsString(o) || !fm_ch_name_ok(o->valuestring)) continue;
        w[k].msno = m;
        snprintf(w[k].b, sizeof w[k].b, "%s", b->valuestring);
        snprintf(w[k].o, sizeof w[k].o, "%s", o->valuestring);
        k++;
    }
    if (!k) { fm_gross_frei(w); w = NULL; }
    *out = w;
    return k;
}

int fm_cl_typen(const cJSON *arr, fm_cl_typ_t **out)
{
    *out = NULL;
    if (!cJSON_IsArray(arr)) return -1;
    int n = cJSON_GetArraySize(arr), k = 0;
    if (!n) return 0;
    fm_cl_typ_t *t = fm_gross_calloc((size_t)(n < FM_CL_TYPEN_MAX ? n : FM_CL_TYPEN_MAX) * sizeof *t);
    if (!t) return -1;
    const cJSON *e;
    cJSON_ArrayForEach(e, arr) {
        const cJSON *b = cJSON_GetObjectItemCaseSensitive(e, "b"), *ty = cJSON_GetObjectItemCaseSensitive(e, "typ");
        int m;
        if (!cJSON_IsObject(e) || !msno_von(cJSON_GetObjectItemCaseSensitive(e, "msno"), &m) || !b_ok(b) || !typ_ok(ty)) continue;
        t[k].msno = m;
        snprintf(t[k].b, sizeof t[k].b, "%s", b->valuestring);
        snprintf(t[k].typ, sizeof t[k].typ, "%s", ty->valuestring);
        if (++k >= FM_CL_TYPEN_MAX) break;
    }
    if (!k) { fm_gross_frei(t); t = NULL; }
    *out = t;
    return k;
}

void fm_cl_setzen(fm_cl_liste_t *l, void *e, size_t n, size_t groesse)
{
    fm_gross_frei(l->e);
    l->e = n ? e : NULL;
    if (!n) fm_gross_frei(e);
    l->n = n;
    l->groesse = groesse;
    l->gen++;
}

int fm_cl_behalten(fm_cl_liste_t *l, unsigned gen_vorher, const unsigned char *behalten)
{
    if (l->gen != gen_vorher) return 0;
    size_t k = 0;
    unsigned char *e = l->e;
    for (size_t i = 0; i < l->n; i++)
        if (behalten[i]) { if (k != i) memmove(e + k * l->groesse, e + i * l->groesse, l->groesse); k++; }
    l->n = k;
    if (!k) { fm_gross_frei(l->e); l->e = NULL; }
    return 1;
}

void *fm_cl_kopie(const fm_cl_liste_t *l, size_t *n, unsigned *gen)
{
    *n = 0;
    *gen = l->gen;
    if (!l->n || !l->e) return NULL;
    void *k = fm_gross_calloc(l->n * l->groesse);
    if (!k) return NULL;
    memcpy(k, l->e, l->n * l->groesse);
    *n = l->n;
    return k;
}
