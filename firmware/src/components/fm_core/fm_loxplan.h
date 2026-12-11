/* Port von FM::Loxplan::waehle_projektdatei und metadaten (Spec
 * 2026-10-08-esp32-p3a-projektdatei, 3.3 und 3.6). Fixture:
 * tests/fixtures/esp_projekt_faelle.json. */
#ifndef FM_LOXPLAN_H
#define FM_LOXPLAN_H
#include <stddef.h>
#include "fm_bkcat.h"

/* sps_*.zip oder sps_*.loxcc, nicht sps_old*, kein Ordner (Gross-/Kleinschreibung egal) */
int fm_lp_kandidat(const char *name, int verz);
/* neueste Programmdatei: absteigend nach Name ohne Gross-/Kleinschreibung, bei
 * Gleichstand die erste; Index oder -1 */
int fm_lp_waehle(const fm_bk_zeile_t *e, size_t n);

/* "" bzw. 0 = fehlt; laengere Werte an einer UTF-8-Grenze gekuerzt (der Server
 * kappt ohnehin auf 32 bzw. 190 Zeichen) */
typedef struct {
    char config_version[1024], creator[1024], cust[1024];
    long long config_ts;
} fm_lp_meta_t;
void fm_lp_metadaten(const char *kopf, size_t n, fm_lp_meta_t *m);

#endif
