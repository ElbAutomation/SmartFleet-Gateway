#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
/* Port von FM::Cron::due (5 Felder, Listen, Bereiche, Schritte, Wochentag 7 = 0,
 * hoechstens zwei Tage Nachholen). Ortszeit = UTC + Versatz. */
#include "fm_cron.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_NACHHOLEN (86400LL * 2)

static int feld(const char *spec, int min, int max, unsigned char *t)
{
    char buf[64];
    if (strlen(spec) >= sizeof buf) return -1;
    strcpy(buf, spec);
    /* leere Listenglieder ("1,,2", ",5", "5,") lehnt Perl ab - strtok_r wuerde sie schlucken */
    size_t bl = strlen(buf);
    if (!bl || buf[0] == ',' || buf[bl - 1] == ',' || strstr(buf, ",,")) return -1;
    char *sv = NULL;
    for (char *teil = strtok_r(buf, ",", &sv); teil; teil = strtok_r(NULL, ",", &sv)) {
        char *sl = strchr(teil, '/');
        int schritt = 1, von, bis;
        if (sl) {
            *sl = 0;
            char *e;
            if (sl[1] < '0' || sl[1] > '9') return -1;   /* kein Vorzeichen, wie Perls [0-9]+ */
            long s = strtol(sl + 1, &e, 10);
            if (*e || s < 1) return -1;
            if (s > max) s = max;   /* groessere Schritte treffen nur "von" - und laufen nicht ueber */
            schritt = (int)s;
        }
        if (!strcmp(teil, "*")) { von = min; bis = max; }
        else {
            char *e;
            long a = strtol(teil, &e, 10);
            if (e == teil || *teil == '-' || *teil == '+') return -1;
            if (*e == '-') {
                char *e2;
                long b = strtol(e + 1, &e2, 10);
                if (e2 == e + 1 || *e2 || e[1] == '-' || e[1] == '+') return -1;
                von = (int)a;
                bis = (int)b;
            } else if (!*e) { von = bis = (int)a; }
            else return -1;
        }
        if (von < min || bis > max || von > bis) return -1;
        for (int v = von; v <= bis; v += schritt) t[v] = 1;
    }
    return 0;
}

typedef struct { unsigned char mi[60], st[24], ta[32], mo[13], wt[8]; } cron_t;

static int parse(const char *a, cron_t *c)
{
    char buf[128], *f[5], *sv = NULL;
    int n = 0;
    if (!a || strlen(a) >= sizeof buf) return -1;
    strcpy(buf, a);
    for (char *p = strtok_r(buf, " \t", &sv); p; p = strtok_r(NULL, " \t", &sv)) {
        if (n == 5) return -1;
        f[n++] = p;
    }
    if (n != 5) return -1;
    memset(c, 0, sizeof *c);
    if (feld(f[0], 0, 59, c->mi) || feld(f[1], 0, 23, c->st) || feld(f[2], 1, 31, c->ta) || feld(f[3], 1, 12, c->mo)
        || feld(f[4], 0, 7, c->wt)) return -1;
    if (c->wt[7]) c->wt[0] = 1;
    return 0;
}

int fm_cron_due(const char *a, long long jetzt, long long zuletzt, int off)
{
    cron_t c;
    if (parse(a, &c) != 0 || zuletzt < 0 || zuletzt >= jetzt) return 0;
    long long von = jetzt - zuletzt > MAX_NACHHOLEN ? jetzt - MAX_NACHHOLEN : zuletzt;
    for (long long t = (von / 60) * 60 + 60; t <= jetzt; t += 60) {
        time_t l = (time_t)(t + off);
        struct tm g;
        gmtime_r(&l, &g);
        if (c.mi[g.tm_min] && c.st[g.tm_hour] && c.mo[g.tm_mon + 1] && c.ta[g.tm_mday] && c.wt[g.tm_wday]) return 1;
    }
    return 0;
}
