/* Ed25519 ueber libsodium - Gegenstueck zu FM::Keys (Perl, openssl-CLI) und
 * FM\Ed (PHP, ext/sodium). Interop belegen tests/fixtures/ed25519*.json und
 * seed_perl.json. */
#ifndef FM_ED_H
#define FM_ED_H
#include <stddef.h>
#include <stdint.h>

int fm_ed_keypair_from_seed(const uint8_t seed[32], uint8_t pub[32], uint8_t sk[64]); /* 0 ok */
int fm_ed_sign(const uint8_t sk[64], const uint8_t *msg, size_t n, uint8_t sig[64]);  /* 0 ok */
int fm_ed_verify(const uint8_t pub[32], const uint8_t *msg, size_t n, const uint8_t sig[64]); /* 1 gueltig, 0 sonst */

#endif
