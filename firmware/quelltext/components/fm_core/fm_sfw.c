/* Kopf eines Firmwarepakets pruefen, bevor ein Byte in die OTA-Partition
 * geht (Spec 2026-10-11-esp32-p4b-fernwartung, 16.2). */
#include "fm_sfw.h"
#include <string.h>

#define KENNUNG "SFGW1\n"

int fm_sfw_kopf(const uint8_t *d, size_t len, const uint8_t pub[32], const char *chip,
                fm_gw_eintrag_t *e, size_t *kopf)
{
    size_t k = sizeof KENNUNG - 1;
    if (memcmp(d, KENNUNG, len < k ? len : k)) return -2;
    if (len <= k) return 1;
    size_t max = len < FM_SFW_KOPF_MAX ? len : FM_SFW_KOPF_MAX;
    const uint8_t *nl = memchr(d + k, '\n', max - k);
    if (!nl) return len < FM_SFW_KOPF_MAX ? 1 : -2;
    fm_gw_eintrag_t alle[2];
    size_t n = 0;
    int rc = fm_gwindex_parse((const char *)d + k, (size_t)(nl - d) - k, pub, NULL, alle, 2, &n);
    if (rc != 0) return rc;
    if (n != 1) return -2;
    if (chip && strcmp(alle[0].chip, chip)) return -3;
    *e = alle[0];
    *kopf = (size_t)(nl - d) + 1;
    return 0;
}
