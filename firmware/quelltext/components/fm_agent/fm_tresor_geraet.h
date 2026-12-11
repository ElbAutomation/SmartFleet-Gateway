/* Passwort-Tresor im Geraet (Spec 2026-10-09-esp32-p4a-tresor, 4-7): NVS,
 * Haken im Sync, Auftrag vault_resend, Fernwartungs-Passwort. Fehler im Tresor
 * halten den Sync nie auf. */
#ifndef FM_TRESOR_GERAET_H
#define FM_TRESOR_GERAET_H
#include "fm_sfx1.h"
#include <stddef.h>
#include "cJSON.h"

void fm_tresor_start(void);                         /* Laden aus NVS */
void fm_tresor_rumpf_erweitern(cJSON *body);        /* vault / vault_widerruf; merkt den gesendeten Stand */
void fm_tresor_antwort(const cJSON *ans);           /* Pin, vault_ok, vault_widerruf_ok, vault_namen */
void fm_tresor_einreihen_alle(void);                /* nach jedem Sync */
int  fm_tresor_job_resend(const cJSON *job, char *r, size_t cap);
void fm_tresor_status(cJSON *o);                    /* Objekt "tresor" */

/* Einrichtungsseite */
int  fm_tresor_zustimmen(int haken, int textversion);   /* 0 ok, -1 haken_fehlt, -2 Speicher */
int  fm_tresor_widerruf(void);                          /* 0 ok */
int  fm_tresor_pin_zuruecksetzen(void);                 /* 0 ok */
int  fm_tresor_passwort_starten(const char *pw);        /* 0 gestartet, -1 ungueltig, -2 laeuft, -3 nicht gekoppelt, -4 Speicher */
void fm_tresor_neu_gekoppelt(void);                     /* nach erfolgreicher Kopplung */
#include <stdint.h>
int  fm_tresor_k(uint8_t k[32]);                         /* K des Fernwartungs-Passworts (P4b); 0 ok, -1 keins */
void fm_tresor_passwort_stand(cJSON *o);
/* Backups mit dem Passwort Tresor (Spec 2026-10-21-backup-tresor): K des
 * Backups fuer den gepinnten Tresor versiegeln. 1 = versiegelt (version
 * gesetzt), 0 = der Server nimmt keine versiegelten Backups (alter Weg),
 * -1 = er nimmt sie, aber kein gueltiger Pin (kein Backup), -2 = Fehler */
int  fm_tresor_backup_siegel(fm_sfx1_t *sfx, char *out, size_t cap, long long *version);                /* {laeuft, prozent, fertig, fehler, gesetzt} */

#endif
