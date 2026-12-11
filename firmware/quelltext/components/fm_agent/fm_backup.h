/* Backup der Miniserver im Datenstrom (Spec 2026-10-06-esp32-p2-backup). */
#ifndef FM_BACKUP_H
#define FM_BACKUP_H
#include <stddef.h>
#include "cJSON.h"

void fm_backup_start(void);                               /* Task: Zeitplan aus desired.backup.cron */
int  fm_backup_auftrag(int msno, char *r, size_t cap);   /* Auftrag backup_now; msno 0 = alle */
void fm_backup_status(cJSON *o);                          /* {backup: {laeuft, letzte}} */
int  fm_backup_projekt(int msno);                         /* Projektpruefung einreihen (msno 0 = alle); FM_BKPLAN_* */
int  fm_backup_projekt_erneut(int msno);                  /* wie oben, auch fuer danach, wenn er gerade laeuft */

#endif
