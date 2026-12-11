/* Absturz-Aufzeichnung (2026-10-12): Grund, Kern und Backtrace einer Panic
 * ueberleben den Neustart im RTC-Speicher und werden danach einmal ins
 * Protokoll geschrieben. Ohne seriellen Mitschnitt war die Ursache der
 * Abstuerze am Testboard nicht zu finden. */
#ifndef FM_ABSTURZ_H
#define FM_ABSTURZ_H
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

/* 10: die Zeile passt samt Log-Praefix in die 256 Byte einer Ringlog-Zeile */
#define FM_ABSTURZ_TIEFE 10
#define FM_ABSTURZ_MAGIC 0x50414e43u   /* "PANC" */

/* Werte wie panic_exception_t in ESP-IDF */
enum { FM_ABSTURZ_DEBUG, FM_ABSTURZ_IWDT, FM_ABSTURZ_TWDT, FM_ABSTURZ_ABORT, FM_ABSTURZ_FEHLER };

typedef struct {
    uint32_t magic, kern, art, adresse, n;
    uint32_t pc[FM_ABSTURZ_TIEFE];
    char task[16];                     /* laufender Task auf dem Kern, "" = unbekannt */
    uint32_t pruef;
} fm_absturz_t;

/* Inline, weil der Panic-Handler sie mit abgeschaltetem Flash-Cache aufruft */
static inline __attribute__((always_inline)) uint32_t fm_absturz_summe(const fm_absturz_t *a)
{
    const uint32_t *w = (const uint32_t *)a;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < offsetof(fm_absturz_t, pruef) / 4; i++) h = (h ^ w[i]) * 16777619u;
    return h;
}

static inline __attribute__((always_inline)) void fm_absturz_setzen(fm_absturz_t *a, int kern, int art,
                                                                      uint32_t adresse, const char *task,
                                                                      const uint32_t *pc, int n)
{
    int i = 0;
    for (; task && i < (int)sizeof a->task - 1 && task[i]; i++) a->task[i] = task[i];
    for (; i < (int)sizeof a->task; i++) a->task[i] = 0;
    if (n > FM_ABSTURZ_TIEFE) n = FM_ABSTURZ_TIEFE;
    if (n < 0) n = 0;
    a->magic = FM_ABSTURZ_MAGIC;
    a->kern = (uint32_t)kern;
    a->art = (uint32_t)art;
    a->adresse = adresse;
    a->n = (uint32_t)n;
    for (i = 0; i < FM_ABSTURZ_TIEFE; i++) a->pc[i] = i < n ? pc[i] : 0;
    a->pruef = fm_absturz_summe(a);
}

int    fm_absturz_gueltig(const fm_absturz_t *a);
void   fm_absturz_loeschen(fm_absturz_t *a);
/* Eine Zeile ohne LF, NUL-terminiert, gekappt auf cap-1; Laenge */
size_t fm_absturz_text(const fm_absturz_t *a, char *out, size_t cap);
/* Meldung an den Server nach einem ungeplanten Neustart (Review P1a). grund
 * wie esp_reset_reason_t: 4 Panik, 5 Interrupt-, 6 Task-, 7 anderer Watchdog,
 * 9 Unterspannung. a: gueltige Aufzeichnung oder NULL. 1 = Meldung in out. */
int    fm_absturz_meldung(int grund, const fm_absturz_t *a, char *out, size_t cap);
/* Dieselbe Meldung mit Code (fm_meldung.h), NULL wenn keine; Aufrufer gibt frei. */
cJSON *fm_absturz_meldung_m(int grund, const fm_absturz_t *a);

#endif
