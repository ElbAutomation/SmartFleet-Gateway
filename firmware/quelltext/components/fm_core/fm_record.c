#include "fm_record.h"
#include "expat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

cJSON *fm_record_build(long long now, cJSON *lb, cJSON *ms,
                       const char *name, const char *version, const char *id)
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddNumberToObject(r, "ts", (double)now);
    cJSON_AddItemToObject(r, "lb", cJSON_IsObject(lb) ? lb : (cJSON_Delete(lb), cJSON_CreateObject()));
    cJSON_AddItemToObject(r, "ms", cJSON_IsArray(ms) ? ms : (cJSON_Delete(ms), cJSON_CreateArray()));
    if (name && *name) cJSON_AddStringToObject(r, "lb_name", name);
    if (version && *version) cJSON_AddStringToObject(r, "lb_version", version);
    if (id && *id) cJSON_AddStringToObject(r, "lb_id", id);
    return r;
}

static const char *text(const cJSON *o, const char *k)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return (cJSON_IsString(v) && *v->valuestring) ? v->valuestring : NULL;
}

static const char *schwere(const cJSON *e)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(e, "severity");
    long n = 0;
    if (cJSON_IsNumber(v)) n = (long)v->valuedouble;
    else if (cJSON_IsString(v)) n = strtol(v->valuestring, NULL, 10);
    return n >= 3 ? "error" : n == 2 ? "warn" : "info";
}

/* FM::Collect::ms_message_text */
static char *titel(const cJSON *e)
{
    const char *t = e ? text(e, "title") : NULL, *a = e ? text(e, "affectedName") : NULL;
    const char *d = e ? text(e, "desc") : NULL;
    char *s;
    if (t && a) {
        size_t n = strlen(t) + strlen(a) + 3;
        s = malloc(n);
        if (s) snprintf(s, n, "%s: %s", t, a);
        return s;
    }
    const char *q = t ? t : d ? d : "Systemmeldung ohne Titel";
    s = malloc(strlen(q) + 1);
    if (s) strcpy(s, q);
    return s;
}

static int vergleich(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

cJSON *fm_ms_message_events(const cJSON *entries, const cJSON *seen, const cJSON *rooms, cJSON **seen_new)
{
    cJSON *ev = cJSON_CreateArray(), *neu = cJSON_CreateObject();
    const cJSON *e, *liste = cJSON_IsArray(entries) ? entries : NULL;
    cJSON_ArrayForEach(e, liste) {
        if (!cJSON_IsObject(e)) continue;
        const char *uuid = text(e, "entryUuid");
        if (!uuid) continue;
        char *t = titel(e);
        if (!t) continue;
        cJSON *merk = cJSON_CreateObject();
        cJSON_AddStringToObject(merk, "titel", t);
        cJSON_DeleteItemFromObjectCaseSensitive(neu, uuid);
        cJSON_AddItemToObject(neu, uuid, merk);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "src", "ms_message");
        cJSON_AddStringToObject(o, "sev", schwere(e));
        cJSON_AddStringToObject(o, "msg", t);
        const char *ru = text(e, "roomUuid");
        const cJSON *raum = (ru && cJSON_IsObject(rooms)) ? cJSON_GetObjectItemCaseSensitive(rooms, ru) : NULL;
        if (cJSON_IsString(raum)) cJSON_AddStringToObject(o, "room", raum->valuestring);
        const char *d = text(e, "desc");
        if (d) cJSON_AddStringToObject(o, "detail", d);
        cJSON_AddItemToArray(ev, o);
        free(t);
    }
    /* verschwundene Eintraege, sortiert nach uuid wie "sort keys %$seen" */
    int n = cJSON_IsObject(seen) ? cJSON_GetArraySize(seen) : 0;
    const char **keys = n ? malloc((size_t)n * sizeof *keys) : NULL;
    int k = 0;
    const cJSON *s;
    if (keys) cJSON_ArrayForEach(s, seen) if (s->string) keys[k++] = s->string;
    if (keys) qsort(keys, (size_t)k, sizeof *keys, vergleich);
    for (int i = 0; i < k; i++) {
        if (cJSON_GetObjectItemCaseSensitive(neu, keys[i])) continue;
        const cJSON *alt = cJSON_GetObjectItemCaseSensitive(seen, keys[i]);
        const char *t = cJSON_IsObject(alt) ? text(alt, "titel") : NULL;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "src", "ms_message_ok");
        cJSON_AddStringToObject(o, "sev", "info");
        cJSON_AddStringToObject(o, "msg", t ? t : "Systemmeldung ohne Titel");
        cJSON_AddItemToArray(ev, o);
    }
    free(keys);
    if (seen_new) *seen_new = neu;
    else cJSON_Delete(neu);
    return ev;
}

/* ------------------------------------------------------------ Geraetebaum */

#define XML_TIEFE 64

typedef struct {
    cJSON *wurzel;
    cJSON *stapel[XML_TIEFE];
    int tiefe;
    int kaputt;
} xml_t;

static void start(void *ud, const XML_Char *name, const XML_Char **attr)
{
    xml_t *x = ud;
    if (x->kaputt) return;
    if (x->tiefe >= XML_TIEFE) { x->kaputt = 1; return; }
    cJSON *k = cJSON_CreateObject();
    cJSON_AddStringToObject(k, "tag", name);
    cJSON *a = cJSON_AddObjectToObject(k, "attrs");
    for (int i = 0; attr[i]; i += 2) cJSON_AddStringToObject(a, attr[i], attr[i + 1]);
    cJSON_AddArrayToObject(k, "children");
    if (x->tiefe == 0) {
        if (x->wurzel) { cJSON_Delete(k); x->kaputt = 1; return; }
        x->wurzel = k;
    } else {
        cJSON_AddItemToArray(cJSON_GetObjectItemCaseSensitive(x->stapel[x->tiefe - 1], "children"), k);
    }
    x->stapel[x->tiefe++] = k;
}

static void ende(void *ud, const XML_Char *name)
{
    (void)name;
    xml_t *x = ud;
    if (!x->kaputt && x->tiefe > 0) x->tiefe--;
}

cJSON *fm_status_xml_parse(const char *xml, size_t len)
{
    if (!xml || !len) return NULL;
    XML_Parser p = XML_ParserCreate(NULL);
    if (!p) return NULL;
    xml_t x;
    memset(&x, 0, sizeof x);
    XML_SetUserData(p, &x);
    XML_SetElementHandler(p, start, ende);
    int ok = XML_Parse(p, xml, (int)len, 1) != XML_STATUS_ERROR;
    XML_ParserFree(p);
    if (!ok || x.kaputt || !x.wurzel || x.tiefe != 0) {
        cJSON_Delete(x.wurzel);
        return NULL;
    }
    return x.wurzel;
}
