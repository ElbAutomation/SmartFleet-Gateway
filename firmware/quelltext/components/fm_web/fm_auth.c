#include "fm_auth.h"
#include "fm_b64.h"
#include "fm_nvs.h"
#include "fm_rpc.h"
#include "fm_rpc_geraet.h"
#include "lwip/sockets.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "mbedtls/md.h"
#include "mbedtls/pkcs5.h"
#include "sodium.h"
#include <stdio.h>
#include <string.h>

#define RUNDEN 10000
#define SITZUNGEN 4
#define SITZUNG_US (15LL * 60 * 1000000)

typedef struct { uint8_t salt[16]; uint8_t hash[32]; } admin_t;
typedef struct { char token[40]; int64_t zuletzt; } sitzung_t;

static sitzung_t s_sitz[SITZUNGEN];
static int s_fehl;
static int64_t s_sperre_bis;
static int s_sperren;

static int ableiten(const char *pw, const uint8_t salt[16], uint8_t out[32])
{
    return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, (const unsigned char *)pw, strlen(pw),
                                         salt, 16, RUNDEN, 32, out) == 0 ? 0 : -1;
}

int fm_auth_admin_gesetzt(void)
{
    admin_t a;
    size_t n = 0;
    return fm_nvs_get_blob("admin", &a, sizeof a, &n) == 0 && n == sizeof a;
}

int fm_auth_admin_setzen(const char *pw)
{
    admin_t a;
    if (!pw || strlen(pw) < FM_AUTH_MIN_LAENGE) return -1;
    esp_fill_random(a.salt, sizeof a.salt);
    if (ableiten(pw, a.salt, a.hash) != 0) return -1;
    int rc = fm_nvs_set_blob("admin", &a, sizeof a);
    sodium_memzero(&a, sizeof a);
    return rc;
}

int fm_auth_sperre_s(void)
{
    int64_t r = s_sperre_bis - esp_timer_get_time();
    return r > 0 ? (int)(r / 1000000) + 1 : 0;
}

int fm_auth_pruefen(const char *pw)
{
    admin_t a;
    uint8_t h[32];
    size_t n = 0;
    if (fm_auth_sperre_s() > 0) return -2;
    if (!pw || fm_nvs_get_blob("admin", &a, sizeof a, &n) != 0 || n != sizeof a) return 0;
    int ok = ableiten(pw, a.salt, h) == 0 && sodium_memcmp(h, a.hash, sizeof h) == 0;
    sodium_memzero(&a, sizeof a);
    sodium_memzero(h, sizeof h);
    if (ok) {
        s_fehl = 0;
        s_sperren = 0;
        return 1;
    }
    if (++s_fehl >= 5) {
        /* 60 s, dann verdoppelt bis hoechstens 15 Minuten */
        int64_t s = 60LL << (s_sperren < 4 ? s_sperren : 4);
        if (s > 900) s = 900;
        s_sperre_bis = esp_timer_get_time() + s * 1000000;
        s_sperren++;
        s_fehl = 0;
    }
    return 0;
}

int fm_auth_sitzung_neu(httpd_req_t *req)
{
    uint8_t r[24];
    int frei = 0;
    int64_t aeltest = INT64_MAX;
    for (int i = 0; i < SITZUNGEN; i++) {
        if (s_sitz[i].zuletzt < aeltest) { aeltest = s_sitz[i].zuletzt; frei = i; }
    }
    esp_fill_random(r, sizeof r);
    if (fm_b64u_encode(r, sizeof r, s_sitz[frei].token, sizeof s_sitz[frei].token) != 0) return -1;
    s_sitz[frei].zuletzt = esp_timer_get_time();
    static char cookie[96];
    snprintf(cookie, sizeof cookie, "fm_s=%s; Path=/; HttpOnly; SameSite=Strict", s_sitz[frei].token);
    return httpd_resp_set_hdr(req, "Set-Cookie", cookie) == ESP_OK ? 0 : -1;
}

static sitzung_t *finden(httpd_req_t *req)
{
    char t[48];
    size_t n = sizeof t;
    if (httpd_req_get_cookie_val(req, "fm_s", t, &n) != ESP_OK || !t[0]) return NULL;
    int64_t jetzt = esp_timer_get_time();
    for (int i = 0; i < SITZUNGEN; i++) {
        sitzung_t *s = &s_sitz[i];
        if (s->token[0] && strlen(s->token) == strlen(t) && sodium_memcmp(s->token, t, strlen(t)) == 0) {
            if (jetzt - s->zuletzt > SITZUNG_US) { memset(s, 0, sizeof *s); return NULL; }
            return s;
        }
    }
    return NULL;
}

/* Fernwartung (Spec P4b 15.3): der RPC-Task ruft die eigene Seite ueber
 * Loopback mit dem Token des Starts. Nur von 127.0.0.1 und nur fuer die
 * Pfade der Fernwartung - alles andere bleibt wie ohne Anmeldung. */
int fm_auth_fern(httpd_req_t *req)
{
    struct sockaddr_in6 peer;
    socklen_t l = sizeof peer;
    int fd = httpd_req_to_sockfd(req);
    if (fd < 0 || getpeername(fd, (struct sockaddr *)&peer, &l) != 0) return 0;
    uint32_t ip4 = 0;
    if (peer.sin6_family == AF_INET) ip4 = ((struct sockaddr_in *)&peer)->sin_addr.s_addr;
    else if (peer.sin6_family == AF_INET6 && IN6_IS_ADDR_V4MAPPED(&peer.sin6_addr)) memcpy(&ip4, &peer.sin6_addr.s6_addr[12], 4);
    if (ip4 != htonl(0x7F000001u)) return 0;
    char h[72];
    if (httpd_req_get_hdr_value_str(req, "X-FM-Fern", h, sizeof h) != ESP_OK || strlen(h) != 64) return 0;
    if (sodium_memcmp(h, fm_rpc_fern_token(), 64) != 0) return 0;
    if (strncmp(req->uri, "/api/", 5) != 0) return 0;
    const char *m = req->method == HTTP_GET ? "GET" : req->method == HTTP_POST ? "POST" : "";
    return fm_fern_erlaubt(m, req->uri + 5);
}

int fm_auth_sitzung_ok(httpd_req_t *req)
{
    if (fm_auth_fern(req)) return 1;
    sitzung_t *s = finden(req);
    if (!s) return 0;
    s->zuletzt = esp_timer_get_time();
    return 1;
}

/* Unter "Sicherheit" (Spec P4b 14): ein falsches altes Passwort zaehlt wie
 * eine fehlgeschlagene Anmeldung. Danach gilt nur noch die eigene Sitzung. */
int fm_auth_admin_aendern(httpd_req_t *req, const char *alt, const char *neu)
{
    if (!neu || strlen(neu) < FM_AUTH_MIN_LAENGE) return -1;
    int r = fm_auth_pruefen(alt);
    if (r != 1) return r;
    if (fm_auth_admin_setzen(neu) != 0) return -3;
    sitzung_t *eigene = finden(req);
    for (int i = 0; i < SITZUNGEN; i++)
        if (&s_sitz[i] != eigene) memset(&s_sitz[i], 0, sizeof s_sitz[i]);
    return 1;
}

void fm_auth_abmelden(httpd_req_t *req)
{
    sitzung_t *s = finden(req);
    if (s) memset(s, 0, sizeof *s);
    httpd_resp_set_hdr(req, "Set-Cookie", "fm_s=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict");
}
