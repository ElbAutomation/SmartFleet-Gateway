#include "fm_events.h"
#include "fm_meldung.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    long long ts;
    char sev[8];
    char *src, *msg, *room, *detail;
    cJSON *m;           /* Code und Werte (fm_meldung), NULL = nur Text */
    int msno;
    int n;
} eintrag_t;

struct fm_events {
    eintrag_t *e;
    size_t anzahl, max;
    size_t unterwegs;   /* vorne entnommen, Quittung steht aus */
};

static char *kopie(const char *s, size_t n)
{
    char *d = malloc(n + 1);
    if (d) { memcpy(d, s, n); d[n] = 0; }
    return d;
}

/* Laenge in Byte nach hoechstens max UTF-8-Zeichen. */
static size_t utf8_bis(const char *s, size_t max)
{
    size_t zeichen = 0, i = 0;
    for (; s[i]; i++) {
        if (((unsigned char)s[i] & 0xC0) != 0x80) {
            if (zeichen == max) break;
            zeichen++;
        }
    }
    return i;
}

static void freigeben(eintrag_t *x)
{
    free(x->src); free(x->msg); free(x->room); free(x->detail);
    cJSON_Delete(x->m);
    memset(x, 0, sizeof *x);
}

fm_events_t *fm_events_new(size_t max_entries)
{
    fm_events_t *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->max = max_entries ? max_entries : 1;
    e->e = calloc(e->max, sizeof *e->e);
    if (!e->e) { free(e); return NULL; }
    return e;
}

static int hinzu(fm_events_t *e, long long now, const char *sev, const char *src, const char *msg,
                 int msno, const char *room, const char *detail, const cJSON *m)
{
    if (!e || !sev || !src || !*src || !msg || !*msg) return 0;
    if (strcmp(sev, "error") && strcmp(sev, "warn") && strcmp(sev, "info") && strcmp(sev, "debug")) return 0;
    size_t ml = utf8_bis(msg, FM_EVENTS_MAX_MSG);
    if (msno < 0) msno = -1;
    /* Eintraege, die gerade unterwegs sind, nicht weiterzaehlen: die Quittung
     * entfernte die Wiederholung sonst ungesendet. */
    for (size_t i = e->unterwegs; i < e->anzahl; i++) {
        eintrag_t *x = &e->e[i];
        if (!strcmp(x->sev, sev) && !strcmp(x->src, src) && strlen(x->msg) == ml && !strncmp(x->msg, msg, ml)
            && x->msno == msno && x->ts >= now - FM_EVENTS_THROTTLE) {
            x->n++;
            return 1;
        }
    }
    if (e->anzahl == e->max) fm_events_drop(e, 1);
    eintrag_t *x = &e->e[e->anzahl];
    x->ts = now;
    strcpy(x->sev, sev);
    x->src = kopie(src, strlen(src));
    x->msg = kopie(msg, ml);
    x->room = room ? kopie(room, strlen(room)) : NULL;
    x->detail = detail ? kopie(detail, strlen(detail)) : NULL;
    x->msno = msno;
    x->n = 1;
    x->m = m ? cJSON_Duplicate(m, 1) : NULL;
    if (!x->src || !x->msg || (room && !x->room) || (detail && !x->detail) || (m && !x->m)) { freigeben(x); return 0; }
    e->anzahl++;
    return 1;
}

int fm_events_add(fm_events_t *e, long long now, const char *sev, const char *src, const char *msg,
                  int msno, const char *room, const char *detail)
{
    return hinzu(e, now, sev, src, msg, msno, room, detail, NULL);
}

int fm_events_add_m(fm_events_t *e, long long now, const char *sev, const char *src, int msno, const cJSON *m)
{
    return fm_events_add_md(e, now, sev, src, msno, m, NULL);
}

int fm_events_add_md(fm_events_t *e, long long now, const char *sev, const char *src, int msno, const cJSON *m,
                     const char *detail)
{
    char msg[600];
    if (!m || !fm_m_text(m, msg, sizeof msg)) return 0;
    return hinzu(e, now, sev, src, msg, msno, NULL, detail && *detail ? detail : NULL, m);
}

cJSON *fm_events_take(fm_events_t *e, size_t max, size_t *taken)
{
    cJSON *a = cJSON_CreateArray();
    size_t n = 0;
    for (; e && n < e->anzahl && n < max; n++) {
        const eintrag_t *x = &e->e[n];
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "ts", (double)x->ts);
        cJSON_AddStringToObject(o, "sev", x->sev);
        cJSON_AddStringToObject(o, "src", x->src);
        cJSON_AddStringToObject(o, "msg", x->msg);
        cJSON_AddNumberToObject(o, "n", x->n);
        if (x->msno >= 0) cJSON_AddNumberToObject(o, "msno", x->msno);
        if (x->room) cJSON_AddStringToObject(o, "room", x->room);
        if (x->detail) cJSON_AddStringToObject(o, "detail", x->detail);
        if (x->m) {
            cJSON_AddStringToObject(o, "code", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x->m, "code")));
            const cJSON *a = cJSON_GetObjectItemCaseSensitive(x->m, "args");
            if (cJSON_IsArray(a)) cJSON_AddItemToObject(o, "args", cJSON_Duplicate(a, 1));
        }
        cJSON_AddItemToArray(a, o);
    }
    if (taken) *taken = n;
    if (e) e->unterwegs = n;
    return a;
}

void fm_events_drop(fm_events_t *e, size_t n)
{
    if (!e) return;
    if (n > e->anzahl) n = e->anzahl;
    for (size_t i = 0; i < n; i++) freigeben(&e->e[i]);
    memmove(e->e, e->e + n, (e->anzahl - n) * sizeof *e->e);
    e->anzahl -= n;
    memset(e->e + e->anzahl, 0, n * sizeof *e->e);
    e->unterwegs = e->unterwegs > n ? e->unterwegs - n : 0;
}

void fm_events_ack(fm_events_t *e, size_t gesendet)
{
    if (!e) return;
    fm_events_drop(e, gesendet < e->unterwegs ? gesendet : e->unterwegs);
    e->unterwegs = 0;
}

size_t fm_events_count(const fm_events_t *e)
{
    return e ? e->anzahl : 0;
}

void fm_events_free(fm_events_t *e)
{
    if (!e) return;
    fm_events_drop(e, e->anzahl);
    free(e->e);
    free(e);
}
