/* Mini-Zertifikat: signiertes JSON in JWS-Kompaktform, b64u(payload) "." b64u(sig),
 * wie FM::Cert (Perl) und FM\Cert (PHP). Signiert wird IMMER die uebertragene
 * Bytefolge b64u(payload), nie ein neu serialisiertes Objekt.
 *
 * Feldtypen streng (typ/sub/pub/iss Strings, v/nbf/exp ganze Zahlen) - sonst
 * urteilen Agent und Server ueber dieselbe Kette verschieden.
 * Pruefreihenfolge der Kette: Struktur -> Typen -> Verkettung -> Fingerabdruck
 * der CA -> Signatur des Blatts -> Zeit -> erwarteter Inhaber. */
#ifndef FM_CERT_H
#define FM_CERT_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int v;
    char typ[8];
    char sub[128];
    char pub[64];
    char iss[128];
    long long nbf, exp;
} fm_cert_t;

/* Liest und prueft die Struktur, NICHT die Signatur (wie FM::Cert::decode). 0 ok. */
int fm_cert_decode(const char *cert, size_t len, fm_cert_t *out, char *err, size_t errcap);

/* 1, wenn die Signatur von issuer_pub stammt. */
int fm_cert_verify_one(const char *cert, size_t len, const uint8_t issuer_pub[32]);

/* Kette "blatt~ca". Vertrauensanker ist allein ca_fp, der Fingerabdruck der CA
 * aus dem Bereitstellungscode (b64u(sha256(Pubkey))). Die Signatur der CA selbst
 * wird nicht geprueft: Server bis 1.7.x tragen eine von der alten Wurzel
 * unterschriebene CA, neuere eine selbst signierte - der Fingerabdruck ersetzt
 * beides. expect_sub NULL = beliebig. 0 ok. */
int fm_cert_verify_chain(const char *chain, const char *expect_typ, const char *expect_sub,
                         long long now, const char *ca_fp,
                         fm_cert_t *leaf, char *err, size_t errcap);

/* b64u(sha256(Pubkey der CA)) - der Fingerprint im Bereitstellungscode. 0 ok. */
int fm_cert_ca_fingerprint(const char *chain, char *out, size_t cap);

#endif
