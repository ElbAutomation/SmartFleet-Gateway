/* CRC-32 (IEEE, wie zlib crc32 und 7z): fm_crc32(0, ...) beginnt, das
 * Ergebnis laesst sich als crc fortsetzen. */
#ifndef FM_CRC32_H
#define FM_CRC32_H
#include <stddef.h>
#include <stdint.h>

uint32_t fm_crc32(uint32_t crc, const uint8_t *p, size_t n);

#endif
