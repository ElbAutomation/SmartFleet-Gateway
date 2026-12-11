#include "fm_crc32.h"

uint32_t fm_crc32(uint32_t crc, const uint8_t *p, size_t n)
{
    static uint32_t tab[256];
    static int init;
    if (!init) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            tab[i] = c;
        }
        init = 1;
    }
    crc = ~crc;
    while (n--) crc = tab[(crc ^ *p++) & 0xff] ^ (crc >> 8);
    return ~crc;
}
