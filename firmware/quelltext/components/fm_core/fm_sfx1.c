#include "fm_sfx1.h"
#include "fm_b64.h"
#include "sodium.h"
#include <string.h>

struct fm_sfx1 {
    uint8_t k[crypto_aead_xchacha20poly1305_ietf_KEYBYTES];
    uint8_t kopf[FM_SFX1_KOPF];
    size_t segment;
    uint8_t *puf, *chiffre;      /* Klartext eines Segments, Ausgabe eines Segments */
    size_t plen;
    uint32_t nr;
    int ende, fehler;
    void (*frei)(void *);
    fm_sfx1_aus_fn aus;
    void *ctx;
};

static void be32(uint8_t *o, uint32_t v)
{
    o[0] = (uint8_t)(v >> 24); o[1] = (uint8_t)(v >> 16); o[2] = (uint8_t)(v >> 8); o[3] = (uint8_t)v;
}

/* Das gepufferte Segment verschluesseln und hinaus */
static int segment_hinaus(fm_sfx1_t *s, int ende)
{
    uint8_t ad[FM_SFX1_KOPF + 5];
    memcpy(ad, s->kopf, FM_SFX1_KOPF);
    be32(ad + FM_SFX1_KOPF, s->nr);
    ad[FM_SFX1_KOPF + 4] = ende ? 1 : 0;
    uint8_t *o = s->chiffre;
    randombytes_buf(o + 4, crypto_aead_xchacha20poly1305_ietf_NPUBBYTES);
    unsigned long long cl = 0;
    if (crypto_aead_xchacha20poly1305_ietf_encrypt(o + 4 + crypto_aead_xchacha20poly1305_ietf_NPUBBYTES, &cl,
            s->puf, s->plen, ad, sizeof ad, NULL, o + 4, s->k) != 0)
        return s->fehler = -1;
    be32(o, (uint32_t)cl);
    if (s->aus(s->ctx, o, 4 + crypto_aead_xchacha20poly1305_ietf_NPUBBYTES + (size_t)cl)) return s->fehler = -1;
    s->nr++;
    s->plen = 0;
    if (ende) s->ende = 1;
    return 0;
}

fm_sfx1_t *fm_sfx1_neu(size_t segment, void *(*mem)(size_t), void (*frei)(void *))
{
    if (segment < 1024 || segment > 1048576 || !mem || !frei) return NULL;
    fm_sfx1_t *s = mem(sizeof *s);
    if (!s) return NULL;
    memset(s, 0, sizeof *s);
    s->segment = segment;
    s->frei = frei;
    s->puf = mem(segment);
    s->chiffre = mem(segment + 4 + crypto_aead_xchacha20poly1305_ietf_NPUBBYTES + crypto_aead_xchacha20poly1305_ietf_ABYTES);
    if (!s->puf || !s->chiffre) { fm_sfx1_frei(s); return NULL; }
    crypto_aead_xchacha20poly1305_ietf_keygen(s->k);
    memcpy(s->kopf, "SFX1\x01", 5);
    randombytes_buf(s->kopf + 5, 16);
    be32(s->kopf + 21, (uint32_t)segment);
    return s;
}

int fm_sfx1_beginnen(fm_sfx1_t *s, fm_sfx1_aus_fn aus, void *ctx)
{
    if (!aus || s->aus) return -1;
    s->aus = aus;
    s->ctx = ctx;
    return aus(ctx, s->kopf, FM_SFX1_KOPF) ? (s->fehler = -1) : 0;
}

int fm_sfx1_daten(fm_sfx1_t *s, const uint8_t *p, size_t n)
{
    if (s->fehler || s->ende || !s->aus) return -1;
    while (n) {
        /* Volles Segment erst hinaus, wenn noch etwas kommt - sonst ist es das letzte */
        if (s->plen == s->segment && segment_hinaus(s, 0)) return -1;
        size_t k = s->segment - s->plen;
        if (k > n) k = n;
        memcpy(s->puf + s->plen, p, k);
        s->plen += k;
        p += k;
        n -= k;
    }
    return 0;
}

int fm_sfx1_ende(fm_sfx1_t *s, const uint8_t startkopf[32], uint8_t out[FM_SFX1_STARTKOPF])
{
    if (s->fehler || s->ende || !s->plen || !s->aus) return -1;
    if (segment_hinaus(s, 1)) return -1;
    uint8_t ad[4 + FM_SFX1_KOPF];
    memcpy(ad, "SFK1", 4);
    memcpy(ad + 4, s->kopf, FM_SFX1_KOPF);
    randombytes_buf(out, crypto_aead_xchacha20poly1305_ietf_NPUBBYTES);
    unsigned long long cl = 0;
    if (crypto_aead_xchacha20poly1305_ietf_encrypt(out + crypto_aead_xchacha20poly1305_ietf_NPUBBYTES, &cl, startkopf, 32,
            ad, sizeof ad, NULL, out, s->k) != 0 || cl != 48)
        return s->fehler = -1;
    return 0;
}

int fm_sfx1_siegel(fm_sfx1_t *s, const fm_tresor_mittel_t *m, const uint8_t enc_pub[32], char *out, size_t cap)
{
    char kb[48];
    if (fm_b64u_encode(s->k, sizeof s->k, kb, sizeof kb) != 0 || strlen(kb) != 43) return -1;
    int rc = fm_tresor_versiegeln(m, enc_pub, (const uint8_t *)kb, 43, out, cap);
    sodium_memzero(kb, sizeof kb);
    return rc;
}

void fm_sfx1_frei(fm_sfx1_t *s)
{
    if (!s) return;
    sodium_memzero(s->k, sizeof s->k);
    if (s->puf) { sodium_memzero(s->puf, s->segment); s->frei(s->puf); }
    if (s->chiffre) s->frei(s->chiffre);
    s->frei(s);
}
