/* Request-Signatur auf Anwendungsebene, wie FM::Sig (Perl) und FM\Sig (PHP).
 * Signiert werden fuenf Felder, durch \n getrennt:
 *   METHODE \n PFAD \n ZEIT \n NONCE \n sha256hex(rumpf)
 * Der Pfad traegt das Praefix der Basis-URL (docs/projekt/krypto.md). */
#ifndef FM_SIG_H
#define FM_SIG_H
#include <stddef.h>
#include <stdint.h>

int fm_sig_string(const char *method, const char *path, long long t, const char *nonce,
                  const uint8_t *body, size_t blen, char *out, size_t cap);   /* 0 ok */

/* Werte der Header X-FM-Site, X-FM-Time, X-FM-Nonce, X-FM-Sig. */
typedef struct {
    char site[100];
    char time[24];
    char nonce[32];
    char sig[100];
} fm_sig_headers_t;

/* nonce NULL: 16 Zufallsbyte, base64url. 0 ok. */
int fm_sig_headers(const uint8_t sk[64], const char *site, const char *method, const char *path,
                   const uint8_t *body, size_t blen, long long t, const char *nonce,
                   fm_sig_headers_t *h);

/* Antwortsignatur des Servers (Header X-FM-Sig) ueber den rohen Rumpf. 1 gueltig, 0 sonst. */
int fm_sig_verify_response(const uint8_t *body, size_t blen, const char *sig_b64u,
                           const uint8_t pub[32]);

#endif
