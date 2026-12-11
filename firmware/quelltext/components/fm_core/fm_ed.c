#include "fm_ed.h"
#include "sodium.h"

static int bereit(void)
{
    return sodium_init() >= 0;   /* 0 = frisch, 1 = schon initialisiert, -1 = Fehler */
}

int fm_ed_keypair_from_seed(const uint8_t seed[32], uint8_t pub[32], uint8_t sk[64])
{
    if (!bereit()) return -1;
    return crypto_sign_seed_keypair(pub, sk, seed) == 0 ? 0 : -1;
}

int fm_ed_sign(const uint8_t sk[64], const uint8_t *msg, size_t n, uint8_t sig[64])
{
    if (!bereit()) return -1;
    return crypto_sign_detached(sig, NULL, msg, n, sk) == 0 ? 0 : -1;
}

int fm_ed_verify(const uint8_t pub[32], const uint8_t *msg, size_t n, const uint8_t sig[64])
{
    if (!bereit()) return 0;
    return crypto_sign_verify_detached(sig, msg, n, pub) == 0 ? 1 : 0;
}
