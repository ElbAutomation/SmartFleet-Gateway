#include "fm_box.h"
#include "fm_b64.h"
#include "fm_nvs.h"
#include "sodium.h"
#include <string.h>

static unsigned char s_pk[crypto_box_PUBLICKEYBYTES], s_sk[crypto_box_SECRETKEYBYTES];
static int s_bereit;

int fm_box_init(void)
{
    size_t n = 0;
    if (sodium_init() < 0) return -1;
    if (fm_nvs_get_blob("boxkey", s_sk, sizeof s_sk, &n) != 0 || n != sizeof s_sk) {
        crypto_box_keypair(s_pk, s_sk);
        if (fm_nvs_set_blob("boxkey", s_sk, sizeof s_sk) != 0) return -1;
    } else {
        crypto_scalarmult_base(s_pk, s_sk);
    }
    s_bereit = 1;
    return 0;
}

int fm_box_pub_b64u(char *out, size_t cap)
{
    if (!s_bereit) return -1;
    return fm_b64u_encode(s_pk, sizeof s_pk, out, cap);
}

static int feld(const cJSON *box, const char *k, unsigned char *out, size_t cap, size_t *len)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(box, k);
    if (!cJSON_IsString(v)) return -1;
    return fm_b64u_decode(v->valuestring, out, cap, len);
}

int fm_box_open(const cJSON *box, char *out, size_t cap)
{
    unsigned char epk[crypto_box_PUBLICKEYBYTES], nonce[crypto_box_NONCEBYTES], ct[768];
    size_t le = 0, ln = 0, lc = 0;
    if (!s_bereit || !cJSON_IsObject(box) || !out || !cap) return -1;
    if (feld(box, "epk", epk, sizeof epk, &le) || le != sizeof epk) return -1;
    if (feld(box, "nonce", nonce, sizeof nonce, &ln) || ln != sizeof nonce) return -1;
    if (feld(box, "ct", ct, sizeof ct, &lc) || lc < crypto_box_MACBYTES) return -1;
    size_t ml = lc - crypto_box_MACBYTES;
    if (ml + 1 > cap) return -1;
    if (crypto_box_open_easy((unsigned char *)out, ct, lc, nonce, epk, s_sk) != 0) return -1;
    out[ml] = 0;
    if (memchr(out, 0, ml)) return -1;   /* kein NUL im Klartext */
    return 0;
}
