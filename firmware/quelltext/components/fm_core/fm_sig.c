#include "fm_sig.h"
#include "fm_b64.h"
#include "fm_ed.h"
#include "sodium.h"
#include <stdio.h>
#include <string.h>

int fm_sig_string(const char *method, const char *path, long long t, const char *nonce,
                  const uint8_t *body, size_t blen, char *out, size_t cap)
{
    uint8_t h[crypto_hash_sha256_BYTES];
    char hex[2 * crypto_hash_sha256_BYTES + 1];
    if (sodium_init() < 0 || !method || !path || !nonce || !out) return -1;
    crypto_hash_sha256(h, body ? body : (const uint8_t *)"", body ? blen : 0);
    sodium_bin2hex(hex, sizeof hex, h, sizeof h);
    int n = snprintf(out, cap, "%s\n%s\n%lld\n%s\n%s", method, path, t, nonce, hex);
    return (n < 0 || (size_t)n >= cap) ? -1 : 0;
}

int fm_sig_headers(const uint8_t sk[64], const char *site, const char *method, const char *path,
                   const uint8_t *body, size_t blen, long long t, const char *nonce,
                   fm_sig_headers_t *h)
{
    char s[512];
    uint8_t sig[64];
    if (!h || !site || strlen(site) >= sizeof h->site || sodium_init() < 0) return -1;
    memset(h, 0, sizeof *h);
    strcpy(h->site, site);
    snprintf(h->time, sizeof h->time, "%lld", t);
    if (nonce) {
        if (strlen(nonce) >= sizeof h->nonce) return -1;
        strcpy(h->nonce, nonce);
    } else {
        uint8_t r[16];
        randombytes_buf(r, sizeof r);
        if (fm_b64u_encode(r, sizeof r, h->nonce, sizeof h->nonce) != 0) return -1;
    }
    if (fm_sig_string(method, path, t, h->nonce, body, blen, s, sizeof s) != 0) return -1;
    if (fm_ed_sign(sk, (const uint8_t *)s, strlen(s), sig) != 0) return -1;
    return fm_b64u_encode(sig, sizeof sig, h->sig, sizeof h->sig);
}

int fm_sig_verify_response(const uint8_t *body, size_t blen, const char *sig_b64u,
                           const uint8_t pub[32])
{
    uint8_t sig[64];
    size_t n = 0;
    if (!sig_b64u || !*sig_b64u || !pub) return 0;
    if (fm_b64u_decode(sig_b64u, sig, sizeof sig, &n) != 0 || n != sizeof sig) return 0;
    return fm_ed_verify(pub, body ? body : (const uint8_t *)"", body ? blen : 0, sig);
}
