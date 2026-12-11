#include "fm_wa.h"

void fm_wa_start(fm_wa_t *w, long long jetzt) { w->letzte_ok = jetzt; }

void fm_wa_ok(fm_wa_t *w, long long jetzt)
{
    if (jetzt > w->letzte_ok) w->letzte_ok = jetzt;
}

int fm_wa_pruefen(fm_wa_t *w, long long jetzt, int scharf)
{
    if (!scharf) { w->letzte_ok = jetzt; return 0; }
    return jetzt - w->letzte_ok >= FM_WA_GRENZE_S;
}

int fm_wa_status(int perform_ok, int code)
{
    if (perform_ok) return code;
    return code == 401 ? 401 : 0;
}
