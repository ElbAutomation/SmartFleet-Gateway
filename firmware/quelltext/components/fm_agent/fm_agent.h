/* Sync und Sammler (Spec P1a, Abschnitt 6) - zwei Tasks, die sich Spool,
 * Meldungen und Sollzustand teilen (Zugriff nur ueber diese Funktionen, sie
 * sperren selbst). Laufzustand bleibt im RAM (Dach-Konzept Abschnitt 4). */
#ifndef FM_AGENT_H
#define FM_AGENT_H
#include "cJSON.h"
#include "fm_meldung.h"
#include "fm_jobs.h"

int    fm_agent_start(void);

/* fuer den Sammler */
cJSON *fm_agent_desired_kopie(void);              /* Kopie des letzten Sollzustands, Aufrufer gibt frei */
void   fm_agent_spool_anhaengen(const cJSON *rec);
void   fm_agent_melden(const char *sev, const char *src, const char *msg, int msno,
                       const char *room, const char *detail);
/* Meldung mit Code und Werten (fm_meldung.h) - der Server zeigt sie in der
 * Sprache des Betrachters. Uebernimmt m. */
void   fm_agent_meldung(const char *sev, const char *src, int msno, cJSON *m);
/* dasselbe mit Detail (Tooltip in der Partner-UI); detail wird kopiert */
void   fm_agent_meldung_d(const char *sev, const char *src, int msno, cJSON *m, const char *detail);
void   fm_collect_task(void *arg);
void   fm_collect_status(cJSON *liste);           /* [{msno, erreichbar}] aus dem letzten Lauf */

/* fuer /api/status: {sync_ok_vor_s, sync_fehler, spool, meldungen, miniserver:[...]} */
void   fm_agent_status(cJSON *o);
/* Signierte POSTs an den Server; 0 = signierte Antwort gelesen. Die Sitzung
 * haelt die Verbindung fuer viele Anfragen (Backup). */
typedef struct fm_agent_sitzung fm_agent_sitzung_t;
fm_agent_sitzung_t *fm_agent_sitzung_neu(void);
int    fm_agent_sitzung_post(fm_agent_sitzung_t *s, const char *pfad_api, const char *body, size_t len, int *status, cJSON **antwort);
void   fm_agent_sitzung_ende(fm_agent_sitzung_t *s);
int    fm_agent_post(const char *pfad_api, const char *body, size_t len, int *status, cJSON **antwort);

#endif
