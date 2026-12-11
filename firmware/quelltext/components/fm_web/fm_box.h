/* Verschluesselte Felder ueber das Einrichtungs-WLAN (Spec P1a 4.1): der
 * Browser verschluesselt mit tweetnacl (nacl.box, Wegwerf-Schluessel, zufaellige
 * Nonce) auf den X25519-Schluessel des Geraets, hier oeffnet libsodium
 * (crypto_box_open_easy, gleiches Verfahren). Schluessel im NVS "boxkey". */
#ifndef FM_BOX_H
#define FM_BOX_H
#include <stddef.h>
#include "cJSON.h"

int fm_box_init(void);                                       /* erzeugt den Schluessel beim ersten Start */
int fm_box_pub_b64u(char *out, size_t cap);                  /* 0 ok */
int fm_box_open(const cJSON *box, char *out, size_t cap);    /* {epk,nonce,ct}; 0 ok, NUL-terminiert */

#endif
