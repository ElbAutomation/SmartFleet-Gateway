/* Meldungen des Agenten an den Partner, wie FM::Events - nur im RAM statt in
 * events.jsonl. Gedrosselt: dieselbe Meldung (sev, src, msg, msno) innerhalb
 * einer Stunde zaehlt nur n hoch, verglichen mit den noch nicht gesendeten
 * Eintraegen. Begrenzt: volle Ablage verwirft vorne. Der Agent darf am Melden
 * nicht scheitern - add() liefert hoechstens 0. */
#ifndef FM_EVENTS_H
#define FM_EVENTS_H
#include <stddef.h>
#include "cJSON.h"

#define FM_EVENTS_MAX_PER_POLL 50
#define FM_EVENTS_THROTTLE 3600
#define FM_EVENTS_MAX_MSG 500   /* Zeichen (UTF-8), nicht Bytes - wie Perls length() */

typedef struct fm_events fm_events_t;

fm_events_t *fm_events_new(size_t max_entries);
int    fm_events_add(fm_events_t *e, long long now, const char *sev, const char *src, const char *msg,
                     int msno, const char *room, const char *detail);   /* msno -1 = ohne */
/* Wie add(), Text aus der Meldung m (fm_meldung.h); Code und Werte gehen mit
 * an den Server. m bleibt beim Aufrufer. */
int    fm_events_add_m(fm_events_t *e, long long now, const char *sev, const char *src, int msno, const cJSON *m);
/* wie fm_events_add_m, mit Detail (lange Angabe neben der Meldung, nicht im Schluessel) */
int    fm_events_add_md(fm_events_t *e, long long now, const char *sev, const char *src, int msno, const cJSON *m,
                        const char *detail);
cJSON *fm_events_take(fm_events_t *e, size_t max, size_t *taken);
void   fm_events_drop(fm_events_t *e, size_t n);
size_t fm_events_count(const fm_events_t *e);
/* Nach erfolgreichem Sync, wie fm_spool_ack(). */
void   fm_events_ack(fm_events_t *e, size_t gesendet);
void   fm_events_free(fm_events_t *e);

#endif
