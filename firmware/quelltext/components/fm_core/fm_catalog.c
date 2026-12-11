#include "fm_catalog.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* 1:1 aus agent/lib/FM/Catalog.pm (@MINISERVER), gleiche Reihenfolge. */
static const fm_metric_t MS[] = {
    { "sys_cpu",               "/jdev/sys/cpu",         "number",    1, 1 },
    { "sys_heap_used",         "/jdev/sys/heap",        "heapused",  1, 1 },
    { "sys_heap_total",        "/jdev/sys/heap",        "heaptotal", 0, 1 },
    { "sys_numtasks",          "/jdev/sys/numtasks",    "number",    0, 0 },
    { "sys_check",             "/jdev/sys/check",       "number",    0, 0 },
    { "sys_temperature",       "/jdev/sys/temperature", "tempcpu",   1, 1 },
    { "sys_temperature_stm32", "/jdev/sys/temperature", "tempstm32", 1, 1 },
    { "sps_state",             "/jdev/sps/state",       "number",    0, 0 },
    { "sps_frequency",         "/jdev/sps/status",      "spsfreq",   0, 0 },
    { "bus_packetssent",       "/jdev/bus/packetssent",     "number", 0, 0 },
    { "bus_packetsreceived",   "/jdev/bus/packetsreceived", "number", 0, 0 },
    { "bus_receiveerrors",     "/jdev/bus/receiveerrors",   "number", 1, 1 },
    { "bus_frameerrors",       "/jdev/bus/frameerrors",     "number", 1, 1 },
    { "bus_overruns",          "/jdev/bus/overruns",        "number", 1, 1 },
    { "bus_parityerrors",      "/jdev/bus/parityerrors",    "number", 1, 1 },
    { "lan_txp", "/jdev/lan/txp", "number", 0, 0 },
    { "lan_txe", "/jdev/lan/txe", "number", 0, 0 },
    { "lan_txc", "/jdev/lan/txc", "number", 0, 0 },
    { "lan_exh", "/jdev/lan/exh", "number", 0, 0 },
    { "lan_txu", "/jdev/lan/txu", "number", 0, 0 },
    { "lan_rxp", "/jdev/lan/rxp", "number", 0, 0 },
    { "lan_eof", "/jdev/lan/eof", "number", 0, 0 },
    { "lan_rxo", "/jdev/lan/rxo", "number", 0, 0 },
    { "lan_nob", "/jdev/lan/nob", "number", 0, 0 },
    { "device_monitor", "DEVICEMONITOR", "number", 1, 0 },
};
#define MS_N (sizeof MS / sizeof *MS)

size_t fm_catalog_ms(const fm_metric_t **table)
{
    if (table) *table = MS;
    return MS_N;
}

size_t fm_catalog_select(const cJSON *wanted, const fm_metric_t **sel, size_t cap)
{
    size_t n = 0;
    for (size_t i = 0; i < MS_N && n < cap; i++) {
        int nehmen;
        if (!cJSON_IsArray(wanted)) {
            nehmen = MS[i].def;
        } else {
            nehmen = 0;
            const cJSON *w;
            cJSON_ArrayForEach(w, wanted) {
                if (cJSON_IsString(w) && !strcmp(w->valuestring, MS[i].key)) { nehmen = 1; break; }
            }
        }
        if (nehmen) sel[n++] = &MS[i];
    }
    return n;
}

static const char *nach_value(const char *p)
{
    /* p zeigt hinter "value"; \s*:\s* ueberspringen */
    while (isspace((unsigned char)*p)) p++;
    if (*p != ':') return NULL;
    p++;
    while (isspace((unsigned char)*p)) p++;
    return p;
}

int fm_ll_value(const char *raw, char *out, size_t cap)
{
    if (!raw || !*raw || !out || !cap) return 0;
    /* erst die Textform "value":"...", ueber die ganze Antwort - dann die Zahlform */
    for (int form = 0; form < 2; form++) {
        for (const char *p = strstr(raw, "\"value\""); p; p = strstr(p + 1, "\"value\"")) {
            const char *q = nach_value(p + 7);
            if (!q) continue;
            if (form == 0 && *q == '"') {
                const char *e = strchr(q + 1, '"');
                if (!e) continue;
                size_t n = (size_t)(e - q - 1);
                if (n >= cap) n = cap - 1;
                memcpy(out, q + 1, n);
                out[n] = 0;
                return 1;
            }
            if (form == 1) {
                size_t n = strspn(q, "0123456789.eE+-");
                if (!n) continue;
                if (n >= cap) n = cap - 1;
                memcpy(out, q, n);
                out[n] = 0;
                return 1;
            }
        }
    }
    return 0;
}

/* -?[0-9]+(\.[0-9]+)? genau an p. Laenge oder 0. */
static size_t zahl_an(const char *p, double *v)
{
    const char *s = p;
    if (*s == '-') s++;
    if (!isdigit((unsigned char)*s)) return 0;
    while (isdigit((unsigned char)*s)) s++;
    if (*s == '.' && isdigit((unsigned char)s[1])) {
        s++;
        while (isdigit((unsigned char)*s)) s++;
    }
    size_t n = (size_t)(s - p);
    char buf[64];
    if (n >= sizeof buf) return 0;
    memcpy(buf, p, n);
    buf[n] = 0;
    if (v) *v = strtod(buf, NULL);
    return n;
}

static int erste_zahl(const char *s, double *v)
{
    for (; *s; s++) if (zahl_an(s, v)) return 1;
    return 0;
}

static int temp_nach(const char *s, double *v)
{
    s += strlen("Cpu Temperature:");
    while (isspace((unsigned char)*s)) s++;
    return zahl_an(s, v) ? 1 : 0;
}

int fm_parse_value(const char *pick, const char *raw, double *v)
{
    if (!pick || !raw) return 0;
    if (!strcmp(pick, "number")) return erste_zahl(raw, v);
    if (!strcmp(pick, "heapused")) {
        const char *s = raw;
        while (isspace((unsigned char)*s)) s++;
        size_t n = zahl_an(s, v);
        if (!n) return 0;
        s += n;
        while (isspace((unsigned char)*s)) s++;
        return *s == '/';
    }
    if (!strcmp(pick, "heaptotal")) {
        for (const char *s = strchr(raw, '/'); s; s = strchr(s + 1, '/')) {
            const char *q = s + 1;
            while (isspace((unsigned char)*q)) q++;
            if (zahl_an(q, v)) return 1;
        }
        return 0;
    }
    if (!strcmp(pick, "spsfreq")) {
        for (const char *s = strchr(raw, '/'); s; s = strchr(s + 1, '/')) {
            const char *q = s + 1;
            while (isspace((unsigned char)*q)) q++;
            if (strncmp(q, "sec", 3)) continue;
            const char *e = s;
            while (e > raw && isspace((unsigned char)e[-1])) e--;
            const char *b = e;
            while (b > raw && (isdigit((unsigned char)b[-1]) || b[-1] == '.')) b--;
            while (b < e && *b == '.') b++;
            if (b < e && zahl_an(b, v)) return 1;
        }
        return 0;
    }
    if (!strcmp(pick, "tempcpu")) {
        for (const char *s = strstr(raw, "Cpu Temperature:"); s; s = strstr(s + 1, "Cpu Temperature:")) {
            if (s - raw >= 6 && !strncmp(s - 6, "STM32 ", 6)) continue;
            if (temp_nach(s, v)) return 1;
        }
        return 0;
    }
    if (!strcmp(pick, "tempstm32")) {
        for (const char *s = strstr(raw, "STM32"); s; s = strstr(s + 1, "STM32")) {
            const char *q = s + 5;
            while (isspace((unsigned char)*q)) q++;
            if (!strncmp(q, "Cpu Temperature:", 16) && temp_nach(q, v)) return 1;
        }
        return 0;
    }
    return 0;
}
