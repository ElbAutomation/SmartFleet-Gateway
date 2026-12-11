/* Meldung mit Code und Werten, siehe fm_meldung.h */
#include "fm_meldung.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

typedef struct { const char *code, *text; } eintrag_t;
#define FM_M_EINTRAG(c, t) { #c, t },
static const eintrag_t KATALOG[] = { FM_MELDUNG_KATALOG(FM_M_EINTRAG) };

const char *fm_m_vorlage(const char *code)
{
    if (!code) return NULL;
    for (size_t i = 0; i < sizeof KATALOG / sizeof *KATALOG; i++)
        if (!strcmp(KATALOG[i].code, code)) return KATALOG[i].text;
    return NULL;
}

cJSON *fm_mz(double v) { return cJSON_CreateNumber(v); }
cJSON *fm_mt(const char *s) { return cJSON_CreateString(s ? s : ""); }

cJSON *fm_m(const char *code, int n, ...)
{
    cJSON *o = cJSON_CreateObject();
    va_list ap;
    va_start(ap, n);
    cJSON *a = n > 0 ? cJSON_CreateArray() : NULL;
    for (int i = 0; i < n; i++) {
        cJSON *w = va_arg(ap, cJSON *);
        if (a) cJSON_AddItemToArray(a, w ? w : cJSON_CreateString(""));
        else cJSON_Delete(w);
    }
    va_end(ap);
    if (!o) { cJSON_Delete(a); return NULL; }
    cJSON_AddStringToObject(o, "code", code ? code : "");
    if (a) cJSON_AddItemToObject(o, "args", a);
    return o;
}

typedef struct { char *p; size_t cap, n; int voll; } puf_t;

static void anhaengen(puf_t *b, const char *s, size_t l)
{
    if (b->voll || b->n + 1 >= b->cap) return;
    size_t frei = b->cap - 1 - b->n;
    if (l > frei) {
        l = frei;
        b->voll = 1;   /* nach dem Kuerzen nichts mehr anhaengen */
        while (l > 0 && ((unsigned char)s[l] & 0xC0) == 0x80) l--;   /* keine halbe UTF-8-Folge */
    }
    memcpy(b->p + b->n, s, l);
    b->n += l;
    b->p[b->n] = 0;
}

static void satz(puf_t *b, const cJSON *m, int tiefe);

static void wert(puf_t *b, const cJSON *w, int tiefe)
{
    if (cJSON_IsString(w)) { anhaengen(b, w->valuestring, strlen(w->valuestring)); return; }
    if (cJSON_IsNumber(w)) {
        char z[32];
        double v = w->valuedouble;
        if (v == floor(v) && fabs(v) < 1e15) snprintf(z, sizeof z, "%lld", (long long)v);
        else {
            snprintf(z, sizeof z, "%.1f", v);
            char *punkt = strchr(z, '.');
            if (punkt) *punkt = ',';   /* Kommazahl wie der Server auf Deutsch */
        }
        anhaengen(b, z, strlen(z));
        return;
    }
    if (cJSON_IsObject(w)) satz(b, w, tiefe + 1);
}

static void satz(puf_t *b, const cJSON *m, int tiefe)
{
    const char *code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(m, "code"));
    const char *t = fm_m_vorlage(code);
    if (!t || tiefe > 3) { if (code) anhaengen(b, code, strlen(code)); return; }
    const cJSON *args = cJSON_GetObjectItemCaseSensitive(m, "args");
    for (const char *p = t; *p;) {
        if (p[0] == '{' && p[1] >= '1' && p[1] <= '9' && p[2] == '}') {
            wert(b, cJSON_GetArrayItem(args, p[1] - '1'), tiefe);
            p += 3;
        } else {
            const char *q = strchr(p + 1, '{');
            size_t l = q ? (size_t)(q - p) : strlen(p);
            anhaengen(b, p, l);
            p += l;
        }
    }
}

size_t fm_m_text(const cJSON *m, char *out, size_t cap)
{
    if (!out || !cap) return 0;
    out[0] = 0;
    puf_t b = { out, cap, 0, 0 };
    if (m) satz(&b, m, 1);
    return b.n;
}
