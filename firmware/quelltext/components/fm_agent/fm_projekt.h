/* Projektdatei im Datenstrom (Spec 2026-10-08-esp32-p3a-projektdatei). */
#ifndef FM_PROJEKT_H
#define FM_PROJEKT_H
#include <stddef.h>
#include "cJSON.h"
#include "fm_ms.h"

void fm_projekt_version(int msno, const char *app_version);  /* fm_collect: Programmversion gelesen */
int  fm_projekt_auftrag(int msno, char *r, size_t cap);      /* Auftrag projekt_neu; msno 0 = alle */
void fm_projekt_lauf(int msno, const fm_ms_t *ms);           /* Backup-Task: eine Pruefung */
void fm_projekt_status(cJSON *o);                            /* {projekt: {letzte}} */

#endif
