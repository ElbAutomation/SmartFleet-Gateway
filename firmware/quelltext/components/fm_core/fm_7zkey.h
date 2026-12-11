#ifndef FM_7ZKEY_H
#define FM_7ZKEY_H
#include "fm_7z.h"

/* UTF-8 -> UTF-16LE ohne Terminator; ungueltiges UTF-8 Byte fuer Byte als
 * Latin-1. Laenge in Byte, (size_t)-1 bei zu kleinem Puffer. */
size_t fm_utf16le(const char *utf8, uint8_t *out, size_t cap);

/* 0 ok, -1 leeres oder zu langes Passwort (ueber 128 UTF-16-Zeichen). */
int fm_7zkey(const fm_7z_mittel_t *m, const char *pw_utf8, uint8_t key[32]);

#endif
