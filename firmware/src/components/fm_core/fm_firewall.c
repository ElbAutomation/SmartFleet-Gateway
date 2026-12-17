/* Application Firewall des Miniservers, siehe fm_firewall.h */
#include "fm_firewall.h"
#include <stddef.h>

int fm_fw_wartezeit(const char *retry_after)
{
    const char *p = retry_after ? retry_after : "";
    int n = 0, ziffern = 0;
    while (*p == ' ') p++;
    for (; *p >= '0' && *p <= '9'; p++, ziffern++) if (n < 100000000) n = n * 10 + (*p - '0');
    while (*p == ' ') p++;
    if (!ziffern || *p) return FM_FW_VORGABE_S;
    return n < 1 ? 1 : n;
}

int fm_fw_warten(int *rest, const char *retry_after)
{
    int s = fm_fw_wartezeit(retry_after);
    if (s > *rest) return 0;
    *rest -= s;
    return s;
}
