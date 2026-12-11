#include "fm_selftest.h"
#include <string.h>
#include <strings.h>

int fm_selftest_erlaubt(const char *basis, const char *url)
{
    if (!basis || !*basis || !url || !*url) return 0;
    if (strncasecmp(url, "http://", 7) != 0 && strncasecmp(url, "https://", 8) != 0) return 0;
    size_t n = strlen(basis);
    while (n > 0 && basis[n - 1] == '/') n--;
    if (n == 0) return 0;
    /* "<basis>/" - der Schraegstrich ist wesentlich: ohne ihn passierte
     * https://fm.example.org.boese.net die Pruefung (wie FM::Selftest). */
    if (strncmp(url, basis, n) != 0 || url[n] != '/') return 0;
    return url[n + 1] != 0;
}

int fm_selftest_faellig(long long last, long long now)
{
    if (last <= 0 || now < last) return 1;
    return now - last > FM_SELFTEST_ABSTAND_S;
}

int fm_selftest_url(const cJSON *desired, char *out, size_t cap)
{
    if (!out || cap == 0) return -1;
    out[0] = 0;
    const cJSON *st = desired ? cJSON_GetObjectItemCaseSensitive(desired, "selftest") : NULL;
    const char *u = cJSON_GetStringValue(st ? cJSON_GetObjectItemCaseSensitive(st, "url") : NULL);
    if (!u || !*u || strlen(u) >= cap) return -1;
    memcpy(out, u, strlen(u) + 1);
    return 0;
}
