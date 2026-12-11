/* Netzwerk ohne Taster, siehe fm_netz.h */
#include "fm_netz.h"
#include "fm_b64.h"
#include <sodium.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

int fm_netz_ip4(const char *s, uint32_t *a)
{
    if (!s) return -1;
    uint32_t r = 0;
    for (int teil = 0; teil < 4; teil++) {
        if (teil && *s++ != '.') return -1;
        if (*s < '0' || *s > '9') return -1;
        if (*s == '0' && s[1] >= '0' && s[1] <= '9') return -1;   /* fuehrende Null */
        unsigned v = 0;
        int n = 0;
        while (*s >= '0' && *s <= '9' && n < 3) { v = v * 10 + (unsigned)(*s++ - '0'); n++; }
        if (v > 255 || (*s >= '0' && *s <= '9')) return -1;
        r = (r << 8) | v;
    }
    if (*s) return -1;
    *a = r;
    return 0;
}

static const char *text(const cJSON *o, const char *k)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

static int nein(char *code, size_t cap, const char *feld)
{
    snprintf(code, cap, "%s", feld);
    return -1;
}

int fm_netz_host_ok(const char *host, const char *mdns)
{
    char h[80];
    size_t n = strlen(host);
    if (n == 0 || n >= sizeof h) return 0;
    memcpy(h, host, n + 1);
    char *p = strchr(h, ':');
    if (p) {
        if (strspn(p + 1, "0123456789") != strlen(p + 1) || !p[1]) return 0;
        *p = 0;
    }
    if (!h[0]) return 0;
    uint32_t a;
    if (fm_netz_ip4(h, &a) == 0) return 1;
    return strcasecmp(h, mdns) == 0;
}

int fm_netz_aus_json(const cJSON *o, const char *pass, const fm_netcfg_t *alt, fm_netcfg_t *c, char *code, size_t cap)
{
    memset(c, 0, sizeof *c);
    if (!cJSON_IsObject(o)) return nein(code, cap, "modus");
    const char *modus = text(o, "modus");
    if (modus && !strcmp(modus, "wlan")) {
        const char *ssid = text(o, "ssid");
        if (!ssid || !*ssid || strlen(ssid) >= sizeof c->ssid) return nein(code, cap, "ssid");
        strcpy(c->modus, "wlan");
        strcpy(c->ssid, ssid);
        c->dhcp = 1;
        if (pass) {
            if (strlen(pass) > 63) return nein(code, cap, "pass");
            strcpy(c->pass, pass);
        } else if (alt && !strcmp(alt->modus, "wlan") && !strcmp(alt->ssid, ssid)) {
            strcpy(c->pass, alt->pass);
        }
        return 0;
    }
    if (!modus || strcmp(modus, "lan")) return nein(code, cap, "modus");
    strcpy(c->modus, "lan");
    c->dhcp = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "dhcp"));
    if (c->dhcp) return 0;
    uint32_t ip, maske, gw, dns;
    const char *s_ip = text(o, "ip"), *s_m = text(o, "maske"), *s_gw = text(o, "gateway"), *s_dns = text(o, "dns");
    if (fm_netz_ip4(s_ip, &ip)) return nein(code, cap, "ip");
    if (fm_netz_ip4(s_m, &maske) || maske == 0 || maske == 0xFFFFFFFFu || ((~maske + 1) & ~maske)) return nein(code, cap, "maske");
    if ((ip & ~maske) == 0 || (ip & ~maske) == ~maske) return nein(code, cap, "ip");
    if (fm_netz_ip4(s_gw, &gw) || (gw & maske) != (ip & maske) || gw == ip
        || (gw & ~maske) == 0 || (gw & ~maske) == ~maske) return nein(code, cap, "gateway");
    if (s_dns && *s_dns && fm_netz_ip4(s_dns, &dns)) return nein(code, cap, "dns");
    strcpy(c->ip, s_ip);
    strcpy(c->maske, s_m);
    strcpy(c->gateway, s_gw);
    if (s_dns && *s_dns) strcpy(c->dns, s_dns);
    return 0;
}

cJSON *fm_netz_json(const fm_netcfg_t *c)
{
    cJSON *o = cJSON_CreateObject();
    if (!o) return NULL;
    cJSON_AddStringToObject(o, "modus", c->modus);
    if (!strcmp(c->modus, "wlan")) {
        cJSON_AddStringToObject(o, "ssid", c->ssid);
        cJSON_AddBoolToObject(o, "pass", c->pass[0] != 0);
    } else {
        cJSON_AddBoolToObject(o, "dhcp", c->dhcp);
        if (!c->dhcp) {
            cJSON_AddStringToObject(o, "ip", c->ip);
            cJSON_AddStringToObject(o, "maske", c->maske);
            cJSON_AddStringToObject(o, "gateway", c->gateway);
            cJSON_AddStringToObject(o, "dns", c->dns);
        }
    }
    return o;
}

void fm_np_start(fm_np_t *p, long long t)
{
    p->aktiv = 1;
    p->start = t;
}

int fm_np_ok(fm_np_t *p, long long t, long long *dauer)
{
    if (!p->aktiv) return 0;
    p->aktiv = 0;
    if (dauer) *dauer = t - p->start;
    return 1;
}

int fm_np_pruefen(fm_np_t *p, long long t, int laeuft)
{
    if (!p->aktiv) return 0;
    if (!laeuft) { p->start = t; return 0; }
    return t - p->start >= FM_NP_GRENZE_S;
}

long long fm_np_rest(const fm_np_t *p, long long t)
{
    if (!p->aktiv) return 0;
    long long r = FM_NP_GRENZE_S - (t - p->start);
    return r > 0 ? r : 0;
}

/* Zaehler wie WebCrypto AES-CTR mit length 64: nur die unteren 8 Byte zaehlen */
static void zaehler_plus(uint8_t z[16])
{
    for (int i = 15; i >= 8; i--)
        if (++z[i]) break;
}

int fm_netz_box_oeffnen(const uint8_t k[32], const char *b64,
                        int (*aes_ecb)(void *ctx, const uint8_t key[32], const uint8_t in[16], uint8_t out[16]),
                        void *ctx, char *out, size_t cap)
{
    uint8_t roh[16 + 64 + 32];
    size_t n = 0;
    if (!b64 || fm_b64u_decode(b64, roh, sizeof roh, &n) != 0 || n < 16 + 32) return -1;
    size_t ct_n = n - 16 - 32;
    if (ct_n + 1 > cap) return -1;
    uint8_t ke[32], km[32], tag[32];
    crypto_auth_hmacsha256(ke, (const uint8_t *)"smartfleet-netz-enc", 19, k);
    crypto_auth_hmacsha256(km, (const uint8_t *)"smartfleet-netz-mac", 19, k);
    crypto_auth_hmacsha256(tag, roh, 16 + ct_n, km);
    int rc = 0;
    if (sodium_memcmp(tag, roh + 16 + ct_n, 32) != 0) {
        rc = -2;
    } else {
        uint8_t z[16], strom[16];
        memcpy(z, roh, 16);
        for (size_t i = 0; i < ct_n; i += 16) {
            if (aes_ecb(ctx, ke, z, strom) != 0) { rc = -1; break; }
            for (size_t j = 0; j < 16 && i + j < ct_n; j++) out[i + j] = (char)(roh[16 + i + j] ^ strom[j]);
            zaehler_plus(z);
        }
        sodium_memzero(strom, sizeof strom);
        if (rc == 0) out[ct_n] = 0;
    }
    sodium_memzero(ke, sizeof ke);
    sodium_memzero(km, sizeof km);
    if (rc != 0) sodium_memzero(out, cap);
    return rc;
}
