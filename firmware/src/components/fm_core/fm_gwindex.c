/* Firmware-Update von GitHub (Open Source, Teil 4), siehe fm_gwindex.h. */
#include "fm_gwindex.h"
#include "fm_version.h"
#include <stdio.h>
#include <string.h>

int fm_gw_tag_version(const char *loc, char *v, size_t cap)
{
    static const char marke[] = "/releases/tag/v";
    const char *p = loc ? strstr(loc, marke) : NULL;
    if (!p) return -1;
    p += sizeof marke - 1;
    if (strlen(p) >= cap || !fm_version_ok(p)) return -1;
    snprintf(v, cap, "%s", p);
    return 0;
}

int fm_gw_wahl(const char *laufend, const char *neueste, int auftrag, const char *ziel,
               const char *gesperrt, char *out, size_t cap)
{
    const char *k = auftrag && ziel && ziel[0] ? ziel : neueste;
    if (!k || !k[0] || !fm_version_ok(k) || fm_version_cmp(k, laufend) <= 0) return 0;
    if (!auftrag && gesperrt && !strcmp(k, gesperrt)) return 0;
    if (strlen(k) >= cap) return 0;
    snprintf(out, cap, "%s", k);
    return 1;
}

int fm_gw_image_kopf(const uint8_t *d, size_t len, uint16_t chip_id, char *v, size_t cap)
{
    if (len >= 1 && d[0] != 0xE9) return -2;
    if (len < FM_GW_KOPF_LEN) return 1;
    if ((uint16_t)(d[12] | d[13] << 8) != chip_id) return -3;
    if (d[32] != 0x32 || d[33] != 0x54 || d[34] != 0xCD || d[35] != 0xAB) return -2;
    const char *s = (const char *)d + 48;
    const char *ende = memchr(s, 0, 32);
    size_t n = ende ? (size_t)(ende - s) : 32;
    if (n == 0 || n == 32 || n >= cap) return -2;
    for (size_t i = 0; i < n; i++) if (s[i] < 0x21 || s[i] > 0x7e) return -2;
    memcpy(v, s, n);
    v[n] = 0;
    return 0;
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
