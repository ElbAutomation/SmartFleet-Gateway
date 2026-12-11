/* Bereitstellungscode FM1-<b64url von {"u","t","f"[,"l"]}> lesen, wie
 * FM::Config::parse_code; dazu das Pfadpraefix der Basis-URL
 * (FM::Config::path_prefix), das in jede Signatur eingeht. */
#ifndef FM_CODE_H
#define FM_CODE_H
#include <stddef.h>

typedef struct {
    char url[256];
    char token[128];
    char fp[64];
    int lb;          /* 1 = Server auf einem LoxBerry ("l":1): TLS ohne Pruefung */
} fm_code_t;

/* allow_http nur fuer Tests (Perl: FM_ALLOW_HTTP). 0 ok. */
int fm_code_parse(const char *code, int allow_http, fm_code_t *out, char *err, size_t errcap);

/* "https://x/fleet/" -> "/fleet", "https://x" -> "". */
void fm_path_prefix(const char *url, char *out, size_t cap);

#endif
