#include "fm_version.h"
#include <ctype.h>
#include <stdlib.h>

static int teile(const char *v, long t[3])
{
    if (!v) return 0;
    for (int i = 0; i < 3; i++) {
        const char *s = v;
        if (!isdigit((unsigned char)*v)) return 0;
        if (v[0] == '0' && isdigit((unsigned char)v[1])) return 0;   /* wie FM\Version::gueltig: keine fuehrende Null */
        t[i] = strtol(v, (char **)&v, 10);
        if (v - s > 5) return 0;
        if (i < 2) { if (*v != '.') return 0; v++; }
    }
    return *v == 0;
}

int fm_version_ok(const char *v) { long t[3]; return teile(v, t); }

int fm_version_cmp(const char *a, const char *b)
{
    long x[3], y[3];
    int oa = teile(a, x), ob = teile(b, y);
    if (!oa || !ob) return oa - ob;
    for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}
