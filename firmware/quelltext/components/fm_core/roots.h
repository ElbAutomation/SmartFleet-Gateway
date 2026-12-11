/* Die eingebauten Vertrauenswurzeln.
 *
 * DIESE DATEI WIRD VON tools/pki/fm-pki root-init ERZEUGT.
 * Nicht von Hand bearbeiten - der naechste Lauf ueberschreibt sie. */
#ifndef FM_ROOTS_H
#define FM_ROOTS_H
#include "fm_cert.h"

static const fm_root_t FM_ROOTS[] = {
    { "root:a", "bePsnrlnd2-UIfqhfpsepdD4V_ZOcWBPy1RM_qF112Y" },
    { "root:b", "GB8RPHDSTd_QZpSosIQVWtI1va6CwmCV2edyv_smkT4" }
};
#define FM_ROOTS_N 2

#endif
