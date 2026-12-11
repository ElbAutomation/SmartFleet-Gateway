#include "fm_spool.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *json;
    size_t len, werte;
} satz_t;

struct fm_spool {
    satz_t *s;
    size_t anzahl, platz, bytes, max_bytes;
    size_t unterwegs;   /* vorne entnommen, Quittung steht aus */
};

fm_spool_t *fm_spool_new(size_t max_bytes)
{
    fm_spool_t *s = calloc(1, sizeof *s);
    if (s) s->max_bytes = max_bytes;
    return s;
}

static size_t groesse(const cJSON *o)
{
    return cJSON_IsObject(o) || cJSON_IsArray(o) ? (size_t)cJSON_GetArraySize(o) : 0;
}

size_t fm_count_values(const cJSON *rec)
{
    if (!cJSON_IsObject(rec)) return 0;
    size_t n = 0;
    const cJSON *lb = cJSON_GetObjectItemCaseSensitive(rec, "lb");
    if (cJSON_IsObject(lb)) n += groesse(lb);
    const cJSON *ms = cJSON_GetObjectItemCaseSensitive(rec, "ms"), *m;
    if (cJSON_IsArray(ms)) {
        cJSON_ArrayForEach(m, ms) {
            if (!cJSON_IsObject(m)) continue;
            const cJSON *rt = cJSON_GetObjectItemCaseSensitive(m, "rt_ms");
            if (rt && !cJSON_IsNull(rt)) n++;
            const cJSON *v = cJSON_GetObjectItemCaseSensitive(m, "v");
            if (cJSON_IsObject(v)) n += groesse(v);
        }
    }
    static const char *listen[] = { "ch", "cr", "ep" };
    for (int i = 0; i < 3; i++) {
        const cJSON *a = cJSON_GetObjectItemCaseSensitive(rec, listen[i]);
        if (cJSON_IsArray(a)) n += groesse(a);
    }
    return n;
}

int fm_spool_append(fm_spool_t *s, const cJSON *rec)
{
    if (!s || !rec) return 0;
    char *j = cJSON_PrintUnformatted(rec);
    if (!j) return 0;
    size_t len = strlen(j);
    while (s->anzahl && s->bytes + len > s->max_bytes) fm_spool_drop(s, 1);
    if (s->anzahl == s->platz) {
        size_t neu = s->platz ? s->platz * 2 : 16;
        satz_t *p = realloc(s->s, neu * sizeof *p);
        if (!p) { cJSON_free(j); return 0; }
        s->s = p;
        s->platz = neu;
    }
    s->s[s->anzahl].json = j;
    s->s[s->anzahl].len = len;
    s->s[s->anzahl].werte = fm_count_values(rec);
    s->anzahl++;
    s->bytes += len;
    return 1;
}

cJSON *fm_spool_take(fm_spool_t *s, size_t max_recs, size_t max_values, size_t *taken)
{
    cJSON *a = cJSON_CreateArray();
    size_t n = 0, werte = 0;
    for (; s && n < s->anzahl && n < max_recs; n++) {
        if (n && werte + s->s[n].werte > max_values) break;
        cJSON *r = cJSON_ParseWithLength(s->s[n].json, s->s[n].len);
        if (!r) break;
        cJSON_AddItemToArray(a, r);
        werte += s->s[n].werte;
    }
    if (taken) *taken = n;
    if (s) s->unterwegs = n;
    return a;
}

void fm_spool_drop(fm_spool_t *s, size_t n)
{
    if (!s) return;
    if (n > s->anzahl) n = s->anzahl;
    for (size_t i = 0; i < n; i++) {
        s->bytes -= s->s[i].len;
        cJSON_free(s->s[i].json);
    }
    memmove(s->s, s->s + n, (s->anzahl - n) * sizeof *s->s);
    s->anzahl -= n;
    s->unterwegs = s->unterwegs > n ? s->unterwegs - n : 0;
}

void fm_spool_ack(fm_spool_t *s, size_t gesendet)
{
    if (!s) return;
    fm_spool_drop(s, gesendet < s->unterwegs ? gesendet : s->unterwegs);
    s->unterwegs = 0;
}

size_t fm_spool_count(const fm_spool_t *s)
{
    return s ? s->anzahl : 0;
}

int fm_sync_may_truncate(const cJSON *ans, size_t sent)
{
    if (!cJSON_IsObject(ans)) return 1;
    const cJSON *r = cJSON_GetObjectItemCaseSensitive(ans, "records");
    if (cJSON_IsNumber(r)) {
        double d = r->valuedouble;
        if (d < 0 || d != (double)(long long)d) return 1;
        return d >= (double)sent;
    }
    if (cJSON_IsString(r) && *r->valuestring) {
        for (const char *p = r->valuestring; *p; p++) if (!isdigit((unsigned char)*p)) return 1;
        return strtod(r->valuestring, NULL) >= (double)sent;
    }
    return 1;
}

void fm_spool_free(fm_spool_t *s)
{
    if (!s) return;
    fm_spool_drop(s, s->anzahl);
    free(s->s);
    free(s);
}
