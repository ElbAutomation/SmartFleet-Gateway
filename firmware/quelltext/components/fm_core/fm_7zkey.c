/* 7zAES-Schluessel: SHA-256 ueber 2^19 Runden von passwort(UTF-16LE) ||
 * zaehler(8 Byte LE), leeres Salt (Dach-Spec 5.4, nachgewiesen in P0). */
#include "fm_7zkey.h"
#include <string.h>

size_t fm_utf16le(const char *s, uint8_t *out, size_t cap)
{
    const uint8_t *p = (const uint8_t *)s;
    size_t o = 0;
    while (*p) {
        uint32_t cp;
        int n;
        if (p[0] < 0x80) { cp = p[0]; n = 1; }
        else if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { cp = ((p[0] & 0x1Fu) << 6) | (p[1] & 0x3F); n = 2; }
        else if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
            cp = ((p[0] & 0x0Fu) << 12) | ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3F);
            n = 3;
        } else if ((p[0] & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
            cp = ((p[0] & 0x07u) << 18) | ((p[1] & 0x3Fu) << 12) | ((p[2] & 0x3Fu) << 6) | (p[3] & 0x3F);
            n = 4;
        } else { cp = p[0]; n = 1; }   /* kein UTF-8: Latin-1 */
        if (cp >= 0x10000) {
            if (o + 4 > cap) return (size_t)-1;
            uint32_t v = cp - 0x10000, hi = 0xD800 + (v >> 10), lo = 0xDC00 + (v & 0x3FF);
            out[o++] = (uint8_t)hi;
            out[o++] = (uint8_t)(hi >> 8);
            out[o++] = (uint8_t)lo;
            out[o++] = (uint8_t)(lo >> 8);
        } else {
            if (o + 2 > cap) return (size_t)-1;
            out[o++] = (uint8_t)cp;
            out[o++] = (uint8_t)(cp >> 8);
        }
        p += n;
    }
    return o;
}

int fm_7zkey(const fm_7z_mittel_t *m, const char *pw, uint8_t key[32])
{
    uint8_t b[256 + 8];
    size_t n = fm_utf16le(pw, b, 256);
    if (n == 0 || n == (size_t)-1) return -1;
    _Alignas(16) uint8_t z[FM_7Z_SHA_ZUSTAND];
    m->sha_start(m->ctx, z);
    for (uint32_t i = 0; i < (1u << 19); i++) {
        for (int k = 0; k < 8; k++) b[n + k] = k < 4 ? (uint8_t)(i >> (8 * k)) : 0;
        m->sha_upd(m->ctx, z, b, n + 8);
    }
    m->sha_ende(m->ctx, z, key);
    memset(b, 0, sizeof b);
    memset(z, 0, sizeof z);
    return 0;
}
