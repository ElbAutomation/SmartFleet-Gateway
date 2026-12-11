/* base64url ohne Fuellzeichen (RFC 4648 §5) - byteweise wie FM::B64 (Perl)
 * und FM\B64 (PHP). Format der Mini-Zertifikate und aller Signaturfelder. */
#ifndef FM_B64_H
#define FM_B64_H
#include <stddef.h>
#include <stdint.h>

/* 0 ok, -1 Puffer zu klein. Schreibt einen NUL-terminierten String. */
int fm_b64u_encode(const uint8_t *in, size_t n, char *out, size_t cap);

/* 0 ok, -1 bei unerlaubtem Zeichen (auch '=' und das Standard-Alphabet),
 * unmoeglicher Laenge (Rest 1) oder zu kleinem Puffer. */
int fm_b64u_decode(const char *in, uint8_t *out, size_t cap, size_t *outlen);

/* Standard-Base64 mit Auffuellung. Laenge ohne NUL, -1 bei zu kleinem Puffer. */
int fm_b64_encode(const uint8_t *in, size_t n, char *out, size_t cap);

#endif
