#include "fm_cert.h"
#include "fm_b64.h"
#include "fm_ed.h"
#include "cJSON.h"
#include "sodium.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fehler(char *err, size_t cap, const char *fmt, ...)
{
    if (err && cap) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(err, cap, fmt, ap);
        va_end(ap);
    }
    return -1;
}

/* Ganze Zahl wie Perls /\A-?[0-9]+\z/: Zahl, kein Bool, ganzzahlig, exakt darstellbar. */
static int ist_ganzzahl(const cJSON *v)
{
    if (!cJSON_IsNumber(v)) return 0;
    double d = v->valuedouble;
    return d == floor(d) && fabs(d) < 9007199254740992.0;
}

static int kopieren(char *ziel, size_t cap, const char *quelle)
{
    size_t n = strlen(quelle);
    if (n >= cap) return -1;
    memcpy(ziel, quelle, n + 1);
    return 0;
}

/* Genau ein Trennzeichen: Teile [0, pos) und (pos, len). */
static int einmal_geteilt(const char *s, size_t len, char trenn, size_t *pos)
{
    const char *p = memchr(s, trenn, len);
    if (!p) return -1;
    if (memchr(p + 1, trenn, len - (size_t)(p - s) - 1)) return -1;
    *pos = (size_t)(p - s);
    return 0;
}

int fm_cert_decode(const char *cert, size_t len, fm_cert_t *out, char *err, size_t errcap)
{
    static const char *pflicht[] = { "v", "typ", "sub", "pub", "iss", "nbf", "exp" };
    static const char *texte[] = { "typ", "sub", "pub", "iss" };
    static const char *zahlen[] = { "v", "nbf", "exp" };
    size_t pos;
    if (!cert || !len) return fehler(err, errcap, "leeres Zertifikat");
    if (einmal_geteilt(cert, len, '.', &pos) != 0)
        return fehler(err, errcap, "erwartet genau zwei durch Punkt getrennte Teile");
    char *b64 = malloc(pos + 1);
    size_t cap = pos;
    uint8_t *json = malloc(cap + 1);
    if (!b64 || !json) { free(b64); free(json); return fehler(err, errcap, "kein Speicher"); }
    memcpy(b64, cert, pos);
    b64[pos] = 0;
    size_t jl = 0;
    int rc = fm_b64u_decode(b64, json, cap, &jl);
    free(b64);
    if (rc != 0) { free(json); return fehler(err, errcap, "Payload ist kein base64url"); }
    json[jl] = 0;
    cJSON *p = cJSON_ParseWithLength((const char *)json, jl);
    free(json);
    if (!p) return fehler(err, errcap, "Payload nicht lesbar");
    if (!cJSON_IsObject(p)) { cJSON_Delete(p); return fehler(err, errcap, "Payload ist kein Objekt"); }
    for (size_t i = 0; i < sizeof pflicht / sizeof *pflicht; i++) {
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(p, pflicht[i]);
        if (!v || cJSON_IsNull(v)) { cJSON_Delete(p); return fehler(err, errcap, "Pflichtfeld fehlt: %s", pflicht[i]); }
    }
    for (size_t i = 0; i < sizeof texte / sizeof *texte; i++) {
        if (!cJSON_IsString(cJSON_GetObjectItemCaseSensitive(p, texte[i]))) {
            cJSON_Delete(p);
            return fehler(err, errcap, "Feld '%s' muss ein String sein", texte[i]);
        }
    }
    for (size_t i = 0; i < sizeof zahlen / sizeof *zahlen; i++) {
        if (!ist_ganzzahl(cJSON_GetObjectItemCaseSensitive(p, zahlen[i]))) {
            cJSON_Delete(p);
            return fehler(err, errcap, "Feld '%s' muss eine Zahl sein", zahlen[i]);
        }
    }
    const cJSON *tier = cJSON_GetObjectItemCaseSensitive(p, "tier");
    if (tier && !cJSON_IsNull(tier) && !cJSON_IsString(tier)) {
        cJSON_Delete(p);
        return fehler(err, errcap, "Feld 'tier' muss ein String sein");
    }
    static const char *opt_zahlen[] = { "max_standorte", "upd" };
    for (size_t i = 0; i < 2; i++) {
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(p, opt_zahlen[i]);
        if (v && !cJSON_IsNull(v) && !ist_ganzzahl(v)) {
            cJSON_Delete(p);
            return fehler(err, errcap, "Feld '%s' muss eine Zahl sein", opt_zahlen[i]);
        }
    }
    const char *typ = cJSON_GetObjectItemCaseSensitive(p, "typ")->valuestring;
    if (strcmp(typ, "ca") && strcmp(typ, "srv") && strcmp(typ, "site")) {
        cJSON_Delete(p);
        return fehler(err, errcap, "unbekannter typ");
    }
    if (cJSON_GetObjectItemCaseSensitive(p, "v")->valuedouble != 1) {
        cJSON_Delete(p);
        return fehler(err, errcap, "nur Formatversion 1");
    }
    fm_cert_t c;
    memset(&c, 0, sizeof c);
    c.v = 1;
    c.nbf = (long long)cJSON_GetObjectItemCaseSensitive(p, "nbf")->valuedouble;
    c.exp = (long long)cJSON_GetObjectItemCaseSensitive(p, "exp")->valuedouble;
    if (kopieren(c.typ, sizeof c.typ, typ)
        || kopieren(c.sub, sizeof c.sub, cJSON_GetObjectItemCaseSensitive(p, "sub")->valuestring)
        || kopieren(c.pub, sizeof c.pub, cJSON_GetObjectItemCaseSensitive(p, "pub")->valuestring)
        || kopieren(c.iss, sizeof c.iss, cJSON_GetObjectItemCaseSensitive(p, "iss")->valuestring)) {
        cJSON_Delete(p);
        return fehler(err, errcap, "Feld zu lang");
    }
    cJSON_Delete(p);
    if (out) *out = c;
    return 0;
}

int fm_cert_verify_one(const char *cert, size_t len, const uint8_t issuer_pub[32])
{
    size_t pos, n = 0;
    uint8_t sig[64];
    char s[100];
    if (!cert || !issuer_pub || einmal_geteilt(cert, len, '.', &pos) != 0) return 0;
    size_t sl = len - pos - 1;
    if (sl >= sizeof s) return 0;
    memcpy(s, cert + pos + 1, sl);
    s[sl] = 0;
    if (fm_b64u_decode(s, sig, sizeof sig, &n) != 0 || n != sizeof sig) return 0;
    return fm_ed_verify(issuer_pub, (const uint8_t *)cert, pos, sig);
}

static int pub32(const char *b64u, uint8_t out[32])
{
    size_t n = 0;
    return (fm_b64u_decode(b64u, out, 32, &n) == 0 && n == 32) ? 0 : -1;
}

int fm_cert_verify_chain(const char *chain, const char *expect_typ, const char *expect_sub,
                         long long now, const fm_root_t *roots, size_t nroots,
                         fm_cert_t *leaf, char *err, size_t errcap)
{
    fm_cert_t l, ca;
    uint8_t root_pub[32], ca_pub[32];
    size_t pos;
    if (!expect_typ) return fehler(err, errcap, "expect_typ ist Pflicht");
    if (!roots || !nroots) return fehler(err, errcap, "keine Vertrauenswurzel bekannt");
    if (!chain || !*chain) return fehler(err, errcap, "leere Kette");
    size_t len = strlen(chain);
    if (einmal_geteilt(chain, len, '~', &pos) != 0) return fehler(err, errcap, "Kette muss genau zwei Glieder haben");
    const char *c_leaf = chain, *c_ca = chain + pos + 1;
    size_t l_leaf = pos, l_ca = len - pos - 1;
    if (fm_cert_decode(c_leaf, l_leaf, &l, err, errcap) != 0) return -1;
    if (fm_cert_decode(c_ca, l_ca, &ca, err, errcap) != 0) return -1;
    if (strcmp(ca.typ, "ca")) return fehler(err, errcap, "zweites Glied hat typ '%s', erwartet 'ca'", ca.typ);
    if (strcmp(l.typ, expect_typ)) return fehler(err, errcap, "Blatt hat typ '%s', erwartet '%s'", l.typ, expect_typ);
    if (strcmp(l.iss, ca.sub)) return fehler(err, errcap, "Blatt nennt als Aussteller '%s', die CA heisst '%s'", l.iss, ca.sub);
    const fm_root_t *r = NULL;
    for (size_t i = 0; i < nroots; i++) if (!strcmp(roots[i].id, ca.iss)) { r = &roots[i]; break; }
    if (!r || pub32(r->pub_b64u, root_pub) != 0) return fehler(err, errcap, "unbekannte Wurzel '%s'", ca.iss);
    if (!fm_cert_verify_one(c_ca, l_ca, root_pub)) return fehler(err, errcap, "Signatur der CA ist ungueltig");
    if (pub32(ca.pub, ca_pub) != 0) return fehler(err, errcap, "Schluessel der CA nicht lesbar");
    if (!fm_cert_verify_one(c_leaf, l_leaf, ca_pub)) return fehler(err, errcap, "Signatur des Blatts ist ungueltig");
    const fm_cert_t *paar[2] = { &ca, &l };
    const char *name[2] = { "CA", "Blatt" };
    for (int i = 0; i < 2; i++) {
        if (now < paar[i]->nbf) return fehler(err, errcap, "%s ist noch nicht gueltig", name[i]);
        if (now > paar[i]->exp) return fehler(err, errcap, "%s ist abgelaufen", name[i]);
    }
    if (expect_sub && strcmp(l.sub, expect_sub))
        return fehler(err, errcap, "Blatt-Inhaber '%s' stimmt nicht mit erwartetem '%s' ueberein", l.sub, expect_sub);
    if (leaf) *leaf = l;
    return 0;
}

int fm_cert_ca_fingerprint(const char *chain, char *out, size_t cap)
{
    fm_cert_t ca;
    uint8_t pub[32], h[crypto_hash_sha256_BYTES];
    size_t pos;
    if (!chain || sodium_init() < 0) return -1;
    size_t len = strlen(chain);
    if (einmal_geteilt(chain, len, '~', &pos) != 0) return -1;
    if (fm_cert_decode(chain + pos + 1, len - pos - 1, &ca, NULL, 0) != 0) return -1;
    if (pub32(ca.pub, pub) != 0) return -1;
    crypto_hash_sha256(h, pub, sizeof pub);
    return fm_b64u_encode(h, sizeof h, out, cap);
}
