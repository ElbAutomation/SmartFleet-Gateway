#include "fm_tresor.h"
#include "fm_b64.h"
#include "fm_ed.h"
#include "fm_gross.h"
#include "sodium.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INFO "smartfleet-vault-v1"   /* FM::Vault::INFO */

static void hmac(const uint8_t *key, size_t kn, const uint8_t *msg, size_t n, uint8_t out[32])
{
    crypto_auth_hmacsha256_state st;
    static const uint8_t leer = 0;
    crypto_auth_hmacsha256_init(&st, kn ? key : &leer, kn);
    crypto_auth_hmacsha256_update(&st, msg, n);
    crypto_auth_hmacsha256_final(&st, out);
}

/* wie FM::Vault::hkdf: PRK = HMAC(salt = leer, ikm), T(i) = HMAC(PRK, T(i-1) | info | i) */
void fm_tresor_hkdf(const uint8_t *ikm, size_t ikm_n, const char *info, uint8_t *out, size_t n)
{
    uint8_t prk[32], t[32];
    size_t tn = 0, o = 0;
    hmac(NULL, 0, ikm, ikm_n, prk);
    for (uint8_t i = 1; o < n; i++) {
        crypto_auth_hmacsha256_state st;
        crypto_auth_hmacsha256_init(&st, prk, sizeof prk);
        crypto_auth_hmacsha256_update(&st, t, tn);
        crypto_auth_hmacsha256_update(&st, (const uint8_t *)info, strlen(info));
        crypto_auth_hmacsha256_update(&st, &i, 1);
        crypto_auth_hmacsha256_final(&st, t);
        tn = sizeof t;
        size_t k = n - o < sizeof t ? n - o : sizeof t;
        memcpy(out + o, t, k);
        o += k;
    }
    sodium_memzero(prk, sizeof prk);
    sodium_memzero(t, sizeof t);
}

/* AES-256-CTR wie openssl enc -aes-256-ctr: Zaehler = IV, 128 Bit big-endian */
static int ctr(const fm_tresor_mittel_t *m, const uint8_t key[32], const uint8_t iv[16], const uint8_t *in, uint8_t *out, size_t n)
{
    uint8_t z[16], ks[16];
    memcpy(z, iv, 16);
    for (size_t o = 0; o < n; o += 16) {
        if (m->aes_ecb(m->ctx, key, z, ks)) return -1;
        size_t k = n - o < 16 ? n - o : 16;
        for (size_t i = 0; i < k; i++) out[o + i] = in[o + i] ^ ks[i];
        for (int i = 15; i >= 0 && ++z[i] == 0; i--) {}
    }
    sodium_memzero(ks, sizeof ks);
    return 0;
}

size_t fm_tresor_siegel_laenge(size_t klartext_n)
{
    size_t roh = 1 + 32 + 16 + klartext_n + 32;
    return (roh * 4 + 2) / 3;
}

static int schluessel(const uint8_t geheim[32], uint8_t ek[32], uint8_t mk[32])
{
    uint8_t okm[64];
    fm_tresor_hkdf(geheim, 32, INFO, okm, sizeof okm);
    memcpy(ek, okm, 32);
    memcpy(mk, okm + 32, 32);
    sodium_memzero(okm, sizeof okm);
    return 0;
}

int fm_tresor_versiegeln(const fm_tresor_mittel_t *m, const uint8_t enc_pub[32],
                         const uint8_t *klar, size_t n, char *out, size_t cap)
{
    if (cap < fm_tresor_siegel_laenge(n) + 1) return -1;
    size_t roh_n = 1 + 32 + 16 + n + 32;
    uint8_t *roh = malloc(roh_n);
    if (!roh) return -1;
    uint8_t esk[32], geheim[32], ek[32], mk[32];
    int rc = -1;
    m->zufall(m->ctx, esk, sizeof esk);
    roh[0] = 1;
    /* crypto_scalarmult lehnt ein gemeinsames Geheimnis aus lauter Nullen ab
     * (wie openssl pkeyutl -derive) */
    if (crypto_scalarmult_base(roh + 1, esk) == 0 && crypto_scalarmult(geheim, esk, enc_pub) == 0) {
        schluessel(geheim, ek, mk);
        m->zufall(m->ctx, roh + 33, 16);
        if (ctr(m, ek, roh + 33, klar, roh + 49, n) == 0) {
            hmac(mk, sizeof mk, roh, 49 + n, roh + 49 + n);
            rc = fm_b64u_encode(roh, roh_n, out, cap) == 0 ? 0 : -1;
        }
    }
    sodium_memzero(esk, sizeof esk);
    sodium_memzero(geheim, sizeof geheim);
    sodium_memzero(ek, sizeof ek);
    sodium_memzero(mk, sizeof mk);
    sodium_memzero(roh, roh_n);
    free(roh);
    return rc;
}

int fm_tresor_oeffnen(const fm_tresor_mittel_t *m, const uint8_t priv[32], const char *siegel,
                      uint8_t *out, size_t cap, size_t *n)
{
    size_t sl = strlen(siegel), roh_n = 0;
    uint8_t *roh = malloc(sl);
    if (!roh) return -1;
    int rc = -1;
    uint8_t geheim[32], ek[32], mk[32], mac[32];
    if (fm_b64u_decode(siegel, roh, sl, &roh_n) == 0 && roh_n >= 81 && roh[0] == 1 && roh_n - 81 <= cap
        && crypto_scalarmult(geheim, priv, roh + 1) == 0) {
        schluessel(geheim, ek, mk);
        size_t ct_n = roh_n - 81;
        hmac(mk, sizeof mk, roh, 49 + ct_n, mac);
        if (sodium_memcmp(mac, roh + 49 + ct_n, 32) == 0 && ctr(m, ek, roh + 33, roh + 49, out, ct_n) == 0) {
            *n = ct_n;
            rc = 0;
        }
    }
    sodium_memzero(geheim, sizeof geheim);
    sodium_memzero(ek, sizeof ek);
    sodium_memzero(mk, sizeof mk);
    free(roh);
    return rc;
}

int fm_tresor_enc_pruefen(const uint8_t ident_pub[32], const char *site, long long version,
                          const char *enc_pub_b64u, const char *enc_sig_b64u)
{
    if (!site || !enc_pub_b64u || !enc_sig_b64u) return 0;
    uint8_t sig[64], enc[32];
    size_t n = 0;
    if (fm_b64u_decode(enc_sig_b64u, sig, sizeof sig, &n) || n != 64) return 0;
    if (fm_b64u_decode(enc_pub_b64u, enc, sizeof enc, &n) || n != 32) return 0;
    char msg[400];
    int l = snprintf(msg, sizeof msg, "smartfleet-vault-enc-v1\n%s\n%lld\n%s", site, version, enc_pub_b64u);
    if (l < 0 || (size_t)l >= sizeof msg) return 0;
    return fm_ed_verify(ident_pub, (const uint8_t *)msg, (size_t)l, sig) == 1;
}

int fm_tresor_utf8_gueltig(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        unsigned c = *p;
        int k;
        unsigned cp;
        if (c < 0x80) { p++; continue; }
        else if ((c & 0xe0) == 0xc0) { k = 1; cp = c & 0x1f; }
        else if ((c & 0xf0) == 0xe0) { k = 2; cp = c & 0x0f; }
        else if ((c & 0xf8) == 0xf0) { k = 3; cp = c & 0x07; }
        else return 0;
        for (int i = 1; i <= k; i++) {
            if ((p[i] & 0xc0) != 0x80) return 0;
            cp = (cp << 6) | (p[i] & 0x3f);
        }
        if ((k == 1 && cp < 0x80) || (k == 2 && cp < 0x800) || (k == 3 && cp < 0x10000)) return 0;
        if (cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return 0;
        p += k + 1;
    }
    return 1;
}

/* JSON-Text wie JSON::PP: " \ und Steuerzeichen escapen, alles andere roh */
static int txt(char *out, size_t cap, size_t *o, const char *s)
{
    if (!fm_tresor_utf8_gueltig(s)) return -1;
    char e[8];
    if (*o + 1 >= cap) return -1;
    out[(*o)++] = '"';
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        const char *x = NULL;
        switch (*p) {
        case '"':  x = "\\\""; break;
        case '\\': x = "\\\\"; break;
        case '\b': x = "\\b"; break;
        case '\f': x = "\\f"; break;
        case '\n': x = "\\n"; break;
        case '\r': x = "\\r"; break;
        case '\t': x = "\\t"; break;
        default:
            if (*p < 0x20) { snprintf(e, sizeof e, "\\u%04x", *p); x = e; }
        }
        if (x) {
            size_t l = strlen(x);
            if (*o + l >= cap) return -1;
            memcpy(out + *o, x, l);
            *o += l;
        } else {
            if (*o + 1 >= cap) return -1;
            out[(*o)++] = (char)*p;
        }
    }
    if (*o + 1 >= cap) return -1;
    out[(*o)++] = '"';
    return 0;
}

static int roh(char *out, size_t cap, size_t *o, const char *s)
{
    size_t l = strlen(s);
    if (*o + l >= cap) return -1;
    memcpy(out + *o, s, l);
    *o += l;
    return 0;
}

int fm_tresor_ms_klartext(int msno, const char *name, const char *user, const char *pass, char *out, size_t cap)
{
    char nr[48], note[48];
    size_t o = 0;
    snprintf(nr, sizeof nr, "{\"msno\":%d,\"name\":", msno);
    snprintf(note, sizeof note, "Miniserver Nr. %d", msno);
    if (roh(out, cap, &o, nr) || txt(out, cap, &o, name ? name : "")
        || roh(out, cap, &o, ",\"note\":") || txt(out, cap, &o, note)
        || roh(out, cap, &o, ",\"pass\":") || txt(out, cap, &o, pass ? pass : "")
        || roh(out, cap, &o, ",\"typ\":\"ms\",\"user\":") || txt(out, cap, &o, user ? user : "")
        || roh(out, cap, &o, "}")) return -1;
    out[o] = 0;
    return 0;
}

int fm_tresor_tunnel_klartext(const char *pass, char *out, size_t cap)
{
    size_t o = 0;
    if (!pass || roh(out, cap, &o, "{\"pass\":") || txt(out, cap, &o, pass) || roh(out, cap, &o, ",\"typ\":\"tunnel\"}")) return -1;
    out[o] = 0;
    return 0;
}

void fm_tresor_hash(const uint8_t seed[32], const char *klartext, char hex[65])
{
    uint8_t h[32];
    hmac(seed, 32, (const uint8_t *)klartext, strlen(klartext), h);
    sodium_bin2hex(hex, 65, h, sizeof h);
}

/* Ein Block (32 Byte reichen): U1 = HMAC(pw, salt | 00000001), Uj = HMAC(pw, Uj-1).
 * Der Schluesselzustand wird einmal vorbereitet und je Runde kopiert. */
void fm_tresor_pbkdf2(const char *pw, const char *salt, uint32_t runden, uint8_t out[32],
                      void (*fortschritt)(void *ctx, uint32_t runde), void *ctx)
{
    crypto_auth_hmacsha256_state basis, st;
    static const uint8_t eins[4] = { 0, 0, 0, 1 };
    uint8_t u[32];
    crypto_auth_hmacsha256_init(&basis, (const uint8_t *)pw, strlen(pw));
    st = basis;
    crypto_auth_hmacsha256_update(&st, (const uint8_t *)salt, strlen(salt));
    crypto_auth_hmacsha256_update(&st, eins, sizeof eins);
    crypto_auth_hmacsha256_final(&st, u);
    memcpy(out, u, 32);
    for (uint32_t j = 2; j <= runden; j++) {
        st = basis;
        crypto_auth_hmacsha256_update(&st, u, sizeof u);
        crypto_auth_hmacsha256_final(&st, u);
        for (int i = 0; i < 32; i++) out[i] ^= u[i];
        if (fortschritt && j % 10000 == 0) fortschritt(ctx, j);
    }
    sodium_memzero(&basis, sizeof basis);
    sodium_memzero(&st, sizeof st);
    sodium_memzero(u, sizeof u);
}

/* ---- Pin ---------------------------------------------------------------- */

static int ganzzahl(const cJSON *v, long long *out)
{
    if (cJSON_IsNumber(v) && v->valuedouble >= 0 && v->valuedouble == (double)(long long)v->valuedouble) {
        *out = (long long)v->valuedouble;
        return 0;
    }
    const char *s = cJSON_GetStringValue(v);
    if (!s || !*s || strlen(s) > 15) return -1;
    for (const char *p = s; *p; p++) if (*p < '0' || *p > '9') return -1;
    *out = atoll(s);
    return 0;
}

/* wie FM::Vault::info_pruefen (ohne pin_defekt - das erkennt das Geraet beim Laden) */
fm_pin_erg_t fm_tresor_pin_pruefen(fm_tresor_pin_t *pin, const char *site, const cJSON *vault, int *geaendert)
{
    *geaendert = 0;
    const char *ident = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(vault, "ident_pub"));
    if (!cJSON_IsObject(vault) || !ident || !*ident) return FM_PIN_KEINER;
    long long ver;
    if (ganzzahl(cJSON_GetObjectItemCaseSensitive(vault, "key_version"), &ver)) return FM_PIN_SIGNATUR;
    const char *enc = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(vault, "enc_pub"));
    const char *sig = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(vault, "enc_sig"));
    uint8_t ip[32];
    size_t n = 0;
    if (strlen(ident) >= sizeof pin->ident_pub || !enc || strlen(enc) >= sizeof pin->enc_pub || !site || strlen(site) >= sizeof pin->site
        || fm_b64u_decode(ident, ip, sizeof ip, &n) || n != 32 || !fm_tresor_enc_pruefen(ip, site, ver, enc, sig))
        return FM_PIN_SIGNATUR;
    if (!pin->belegt) {
        memset(pin, 0, sizeof *pin);
        strcpy(pin->ident_pub, ident);
        strcpy(pin->enc_pub, enc);
        strcpy(pin->site, site);
        pin->version = ver;
        pin->belegt = 1;
        *geaendert = 1;
        return FM_PIN_GEPINNT;
    }
    if (strcmp(pin->ident_pub, ident)) return FM_PIN_IDENTITAET;
    if (ver < pin->version) return FM_PIN_SIGNATUR;
    if (ver != pin->version || strcmp(pin->enc_pub, enc)) {
        pin->version = ver;
        strcpy(pin->enc_pub, enc);
        *geaendert = 1;
    }
    return FM_PIN_OK;
}

char *fm_tresor_pin_json(const fm_tresor_pin_t *pin)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "ident_pub", pin->ident_pub);
    cJSON_AddStringToObject(o, "enc_pub", pin->enc_pub);
    cJSON_AddStringToObject(o, "site", pin->site);
    cJSON_AddNumberToObject(o, "version", (double)pin->version);
    char *j = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return j;
}

int fm_tresor_pin_aus_json(fm_tresor_pin_t *pin, const char *json)
{
    memset(pin, 0, sizeof *pin);
    cJSON *o = cJSON_Parse(json);
    const char *i = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "ident_pub"));
    const char *e = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "enc_pub"));
    const char *s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "site"));
    long long v;
    int rc = -1;
    if (i && e && s && *i && strlen(i) < sizeof pin->ident_pub && strlen(e) < sizeof pin->enc_pub && strlen(s) < sizeof pin->site
        && ganzzahl(cJSON_GetObjectItemCaseSensitive(o, "version"), &v) == 0) {
        strcpy(pin->ident_pub, i);
        strcpy(pin->enc_pub, e);
        strcpy(pin->site, s);
        pin->version = v;
        pin->belegt = 1;
        rc = 0;
    }
    cJSON_Delete(o);
    return rc;
}

int fm_tresor_pin_enc(const fm_tresor_pin_t *pin, uint8_t enc[32])
{
    size_t n = 0;
    return pin->belegt && fm_b64u_decode(pin->enc_pub, enc, 32, &n) == 0 && n == 32 ? 0 : -1;
}

/* ---- Korb --------------------------------------------------------------- */

static int finde(const fm_tresor_korb_t *k, const char *key)
{
    for (int i = 0; i < k->n; i++) if (!strcmp(k->e[i].key, key)) return i;
    return -1;
}
static int finde_h(const fm_tresor_korb_t *k, const char *key)
{
    for (int i = 0; i < k->nh; i++) if (!strcmp(k->h[i].key, key)) return i;
    return -1;
}

static void entfernen(fm_tresor_korb_t *k, int i)
{
    free(k->e[i].cipher);
    k->e[i] = k->e[--k->n];
    memset(&k->e[k->n], 0, sizeof k->e[k->n]);
}

void fm_tresor_korb_frei(fm_tresor_korb_t *k)
{
    for (int i = 0; i < k->n; i++) free(k->e[i].cipher);
    memset(k, 0, sizeof *k);
}

static void merken(fm_tresor_korb_t *k, const char *key, const char *hash)
{
    int i = finde_h(k, key);
    if (i < 0) {
        if (k->nh >= FM_TRESOR_MAX) return;
        i = k->nh++;
        snprintf(k->h[i].key, sizeof k->h[i].key, "%s", key);
    }
    snprintf(k->h[i].hash, sizeof k->h[i].hash, "%s", hash);
}

int fm_tresor_korb_aus_json(fm_tresor_korb_t *k, const char *json)
{
    fm_tresor_korb_frei(k);
    cJSON *o = cJSON_Parse(json);
    if (!cJSON_IsObject(o)) { cJSON_Delete(o); return -1; }
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "e")) {
        const char *key = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "k"));
        const char *c = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "c"));
        const char *h = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(x, "h"));
        long long v;
        if (!key || !c || strlen(key) >= 16 || ganzzahl(cJSON_GetObjectItemCaseSensitive(x, "v"), &v)) continue;
        char *kc = fm_gross_calloc(strlen(c) + 1);   /* am Geraet PSRAM; free() gibt es frei */
        if (!kc) continue;
        strcpy(kc, c);
        fm_tresor_einreihen(k, key, kc, v, h ? h : "");
    }
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "h")) {
        const char *h = cJSON_GetStringValue(x);
        if (x->string && h && strlen(x->string) < 16 && strlen(h) < 65) merken(k, x->string, h);
    }
    k->widerruf = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "w"));
    cJSON_Delete(o);
    return 0;
}

char *fm_tresor_korb_json(const fm_tresor_korb_t *k)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "v", 2);
    cJSON *e = cJSON_AddArrayToObject(o, "e");
    for (int i = 0; i < k->n; i++) {
        cJSON *x = cJSON_CreateObject();
        cJSON_AddStringToObject(x, "k", k->e[i].key);
        cJSON_AddStringToObject(x, "c", k->e[i].cipher);
        cJSON_AddNumberToObject(x, "v", (double)k->e[i].version);
        cJSON_AddStringToObject(x, "h", k->e[i].hash);
        cJSON_AddItemToArray(e, x);
    }
    cJSON *h = cJSON_AddObjectToObject(o, "h");
    for (int i = 0; i < k->nh; i++) cJSON_AddStringToObject(h, k->h[i].key, k->h[i].hash);
    cJSON_AddBoolToObject(o, "w", k->widerruf);
    char *j = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return j;
}

int fm_tresor_soll_einreihen(const fm_tresor_korb_t *k, const char *key, const char *hash)
{
    int i = finde_h(k, key);
    if (i >= 0 && !strcmp(k->h[i].hash, hash)) return 0;     /* vom Server quittiert */
    i = finde(k, key);
    if (i >= 0 && !strcmp(k->e[i].hash, hash)) return 0;     /* wartet auf die Quittung */
    return 1;
}

int fm_tresor_einreihen(fm_tresor_korb_t *k, const char *key, char *cipher, long long version, const char *hash)
{
    if (strlen(key) >= sizeof k->e[0].key) { free(cipher); return -1; }
    int i = finde(k, key);
    if (i < 0) {
        if (k->n >= FM_TRESOR_MAX) { free(cipher); return -1; }
        i = k->n++;
        memset(&k->e[i], 0, sizeof k->e[i]);
        strcpy(k->e[i].key, key);
    } else {
        free(k->e[i].cipher);
    }
    k->e[i].cipher = cipher;
    k->e[i].version = version;
    snprintf(k->e[i].hash, sizeof k->e[i].hash, "%s", hash ? hash : "");
    return 0;
}

cJSON *fm_tresor_rumpf(const fm_tresor_korb_t *k)
{
    if (!k->n) return NULL;
    cJSON *a = cJSON_CreateArray();
    for (int i = 0; i < k->n; i++) {
        cJSON *x = cJSON_CreateObject();
        cJSON_AddStringToObject(x, "entry_key", k->e[i].key);
        cJSON_AddNumberToObject(x, "key_version", (double)k->e[i].version);
        cJSON_AddStringToObject(x, "cipher", k->e[i].cipher);
        cJSON_AddItemToArray(a, x);
    }
    return a;
}

/* wie FM::Vault::bestaetigt: nur loeschen, wenn im Korb noch der gesendete
 * Chiffretext liegt; erst jetzt gilt das Passwort als uebertragen */
int fm_tresor_quittung(fm_tresor_korb_t *k, const cJSON *vault_ok, const cJSON *gesendet)
{
    int geaendert = 0;
    if (!gesendet) return 0;   /* nichts gesendet: nichts quittierbar (wie Perl mit leerem $gesendet) */
    const cJSON *x;
    cJSON_ArrayForEach(x, vault_ok) {
        const char *key = cJSON_GetStringValue(x);
        if (!key) continue;
        int i = finde(k, key);
        if (i < 0) continue;
        const char *c = NULL;
        const cJSON *g;
        cJSON_ArrayForEach(g, gesendet) {
            const char *gk = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(g, "entry_key"));
            if (gk && !strcmp(gk, key)) c = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(g, "cipher"));
        }
        if (!c || strcmp(c, k->e[i].cipher)) continue;
        if (k->e[i].hash[0]) merken(k, key, k->e[i].hash);
        entfernen(k, i);
        geaendert = 1;
    }
    return geaendert;
}

void fm_tresor_leeren(fm_tresor_korb_t *k)
{
    int w = k->widerruf;
    fm_tresor_korb_frei(k);
    k->widerruf = w;
}

void fm_tresor_widerrufen(fm_tresor_korb_t *k)
{
    fm_tresor_korb_frei(k);
    k->widerruf = 1;
}

void fm_tresor_merker_verwerfen(fm_tresor_korb_t *k) { k->nh = 0; memset(k->h, 0, sizeof k->h); }

/* wie FM::Vault::namen_speichern (190 Byte, an einer Zeichengrenze gekuerzt) */
cJSON *fm_tresor_namen(const cJSON *roh)
{
    if (!cJSON_IsObject(roh)) return NULL;
    cJSON *o = cJSON_CreateObject();
    const cJSON *x;
    cJSON_ArrayForEach(x, roh) {
        const char *k = x->string, *v = cJSON_GetStringValue(x);
        if (!k || !v || !*v || strncmp(k, "ms", 2)) continue;
        size_t kl = strlen(k);
        if (kl < 3 || kl > 5) continue;
        int ziffern = 1;
        for (size_t i = 2; i < kl; i++) if (k[i] < '0' || k[i] > '9') ziffern = 0;
        if (!ziffern || !fm_tresor_utf8_gueltig(v)) continue;
        char b[191];
        size_t l = strlen(v);
        if (l > 190) { l = 190; while (l && ((unsigned char)v[l] & 0xc0) == 0x80) l--; }
        memcpy(b, v, l);
        b[l] = 0;
        cJSON_AddStringToObject(o, k, b);
    }
    return o;
}
