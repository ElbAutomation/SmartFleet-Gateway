/* Rechenbausteine des 7z-Writers auf dem Geraet (Spec 2026-10-06-esp32-p2-backup,
 * 6): Deflate aus dem ROM (tdefl, Zustand im PSRAM), AES-CBC und SHA-256 ueber
 * mbedTLS (Hardware), Zufall aus dem Hardware-RNG. */
#include "fm_7z_mittel.h"
#include "miniz.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "mbedtls/aes.h"
#include "mbedtls/sha256.h"
#include <string.h>

_Static_assert(sizeof(mbedtls_sha256_context) <= FM_7Z_SHA_ZUSTAND, "SHA-Zustand zu gross");

typedef struct {
    tdefl_compressor *c;
    fm_7z_aus_fn aus;
    void *aus_ctx;
    int fehler;
} mittel_t;

static mittel_t s_m;

/* Der ROM kennt tdefl_create_comp_flags_from_zip_params nicht (P0): Stufe 1 =
 * eine Probe je Suche, gierig - wie miniz fuer level 1. */
#define FLAGS_STUFE1 (1 | TDEFL_GREEDY_PARSING_FLAG)

static mz_bool hinaus(const void *p, int len, void *u)
{
    mittel_t *m = u;
    if (m->aus(m->aus_ctx, p, (size_t)len)) {
        m->fehler = 1;
        return MZ_FALSE;
    }
    return MZ_TRUE;
}

static int d_start(void *c)
{
    mittel_t *m = c;
    if (!m->c) m->c = heap_caps_malloc(sizeof(tdefl_compressor), MALLOC_CAP_SPIRAM);
    if (!m->c) return -1;
    m->fehler = 0;
    return tdefl_init(m->c, hinaus, m, FLAGS_STUFE1) == TDEFL_STATUS_OKAY ? 0 : -1;
}

static int d_lauf(void *c, const uint8_t *in, size_t n, int ende, fm_7z_aus_fn aus, void *ac)
{
    mittel_t *m = c;
    m->aus = aus;
    m->aus_ctx = ac;
    tdefl_status s = tdefl_compress_buffer(m->c, in, n, ende ? TDEFL_FINISH : TDEFL_NO_FLUSH);
    if (m->fehler) return -1;
    return (ende ? s == TDEFL_STATUS_DONE : s == TDEFL_STATUS_OKAY) ? 0 : -1;
}

static int aes(void *c, const uint8_t key[32], uint8_t iv[16], uint8_t *b, size_t n)
{
    (void)c;
    mbedtls_aes_context a;
    mbedtls_aes_init(&a);
    int r = mbedtls_aes_setkey_enc(&a, key, 256) || mbedtls_aes_crypt_cbc(&a, MBEDTLS_AES_ENCRYPT, n, iv, b, b);
    mbedtls_aes_free(&a);
    return r ? -1 : 0;
}

static void sh_start(void *c, void *z) { (void)c; mbedtls_sha256_init(z); mbedtls_sha256_starts(z, 0); }
static void sh_upd(void *c, void *z, const uint8_t *p, size_t n) { (void)c; mbedtls_sha256_update(z, p, n); }
static void sh_ende(void *c, void *z, uint8_t o[32]) { (void)c; mbedtls_sha256_finish(z, o); mbedtls_sha256_free(z); }
static void zuf(void *c, uint8_t *o, size_t n) { (void)c; esp_fill_random(o, n); }
static void *mem(void *c, size_t n) { (void)c; return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
static void frei(void *c, void *p) { (void)c; heap_caps_free(p); }

void fm_7z_mittel_geraet(fm_7z_mittel_t *m)
{
    *m = (fm_7z_mittel_t){ &s_m, d_start, d_lauf, aes, sh_start, sh_upd, sh_ende, zuf, mem, frei };
}

void fm_7z_mittel_frei(void)
{
    heap_caps_free(s_m.c);
    s_m.c = NULL;
}
