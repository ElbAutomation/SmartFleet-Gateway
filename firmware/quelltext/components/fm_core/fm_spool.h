/* Zwischenspeicher zwischen Sammler und Transporter, wie FM::Spool und
 * FM::Sync - im RAM statt auf der RAM-Disk. Ein Neustart verliert ihn, wie beim
 * Plugin. Volle Ablage verwirft vorne (aelteste zuerst). */
#ifndef FM_SPOOL_H
#define FM_SPOOL_H
#include <stddef.h>
#include "cJSON.h"

#define FM_SYNC_MAX 50
#define FM_SYNC_MAX_VALUES 4000

typedef struct fm_spool fm_spool_t;

fm_spool_t *fm_spool_new(size_t max_bytes);
int    fm_spool_append(fm_spool_t *s, const cJSON *rec);
/* Hoechstens max_recs Saetze und max_values Werte; mindestens einer, falls vorhanden. */
cJSON *fm_spool_take(fm_spool_t *s, size_t max_recs, size_t max_values, size_t *taken);
void   fm_spool_drop(fm_spool_t *s, size_t n);
/* Nach erfolgreichem Sync: entfernt die gesendeten Saetze. Hat ein voller
 * Spool waehrend des Syncs vorne verworfen, nur die noch vorhandenen davon -
 * nie einen ungesendeten (wie FM::Spool::truncate_to). */
void   fm_spool_ack(fm_spool_t *s, size_t gesendet);
size_t fm_spool_count(const fm_spool_t *s);
size_t fm_count_values(const cJSON *rec);
/* Wie FM::Sync::may_truncate: nur kuerzen, wenn der Server alle gesendeten
 * Saetze verarbeitet hat (oder als aelterer Server nichts dazu sagt). */
int    fm_sync_may_truncate(const cJSON *ans, size_t sent);
void   fm_spool_free(fm_spool_t *s);

#endif
