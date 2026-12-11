/* Absturz-Aufzeichnung (2026-10-12), siehe fm_absturz.h */
#include "fm_absturz.h"
#include "fm_meldung.h"
#include <stdio.h>
#include <string.h>

int fm_absturz_gueltig(const fm_absturz_t *a)
{
    return a->magic == FM_ABSTURZ_MAGIC && a->n <= FM_ABSTURZ_TIEFE && a->pruef == fm_absturz_summe(a);
}

void fm_absturz_loeschen(fm_absturz_t *a)
{
    memset(a, 0, sizeof *a);
}

size_t fm_absturz_text(const fm_absturz_t *a, char *out, size_t cap)
{
    static const char *const ARTEN[] = { "Debug-Ausnahme", "Interrupt-Watchdog", "Task-Watchdog", "abort()", "Ausnahme" };
    if (!cap) return 0;
    char buf[96 + FM_ABSTURZ_TIEFE * 11 + 32];
    int p;
    char art[24];
    if (a->art < sizeof ARTEN / sizeof *ARTEN) snprintf(art, sizeof art, "%s", ARTEN[a->art]);
    else snprintf(art, sizeof art, "Art %u", (unsigned)a->art);
    char task[sizeof a->task];
    memcpy(task, a->task, sizeof task);
    task[sizeof task - 1] = 0;
    p = snprintf(buf, sizeof buf, "Absturz vor dem Neustart: %s auf Kern %u (Task %s) bei 0x%08x, Backtrace",
                 art, (unsigned)a->kern, task[0] ? task : "?", (unsigned)a->adresse);
    for (uint32_t i = 0; i < a->n && i < FM_ABSTURZ_TIEFE; i++)
        p += snprintf(buf + p, sizeof buf - (size_t)p, " 0x%08x", (unsigned)a->pc[i]);
    size_t n = (size_t)p < cap - 1 ? (size_t)p : cap - 1;
    memcpy(out, buf, n);
    out[n] = 0;
    return n;
}

cJSON *fm_absturz_meldung_m(int grund, const fm_absturz_t *a)
{
    const char *t = grund == 4 ? "fw_neustart_absturz" : grund == 5 ? "fw_neustart_iwdt"
                  : grund == 6 ? "fw_neustart_twdt" : grund == 7 ? "fw_neustart_wdt"
                  : grund == 9 ? "fw_neustart_unterspannung" : NULL;
    if (!t) return NULL;
    if (!a) return fm_m(t, 0);
    static const char *const ARTEN[] = { "fw_art_debug", "fw_art_iwdt", "fw_art_twdt", "fw_art_abort", "fw_art_ausnahme" };
    char task[sizeof a->task], adr[12], bt[FM_ABSTURZ_TIEFE * 11 + 1] = "";
    memcpy(task, a->task, sizeof task);
    task[sizeof task - 1] = 0;
    snprintf(adr, sizeof adr, "0x%08x", (unsigned)a->adresse);
    int p = 0;
    for (uint32_t i = 0; i < a->n && i < FM_ABSTURZ_TIEFE; i++)
        p += snprintf(bt + p, sizeof bt - (size_t)p, " 0x%08x", (unsigned)a->pc[i]);
    return fm_m("fw_absturz_details", 6, fm_m(t, 0),
                a->art < sizeof ARTEN / sizeof *ARTEN ? fm_m(ARTEN[a->art], 0) : fm_m("fw_art_nr", 1, fm_mz(a->art)),
                fm_mz(a->kern), fm_mt(task[0] ? task : "?"), fm_mt(adr), fm_mt(bt));
}

int fm_absturz_meldung(int grund, const fm_absturz_t *a, char *out, size_t cap)
{
    if (!cap) return 0;
    cJSON *m = fm_absturz_meldung_m(grund, a);
    if (!m) return 0;
    fm_m_text(m, out, cap);
    cJSON_Delete(m);
    return 1;
}
