/* Reihenfolge der Backups (Nutzervorgabe 2026-10-08): immer nur ein Miniserver
 * im Backup, weitere Auftraege und der Zeitplan warten in einer Warteschlange.
 * Projektpruefungen (Spec 2026-10-08-esp32-p3a-projektdatei, 3.2) laufen in
 * derselben Warteschlange, vor den Backups.
 * Rein, ohne Sperre - der Aufrufer schuetzt den Zustand (fm_backup.c). */
#ifndef FM_BKPLAN_H
#define FM_BKPLAN_H
#include <stdint.h>

typedef struct {
    uint16_t warte;   /* Bit n = Backup von Miniserver n wartet (1..15) */
    uint16_t warte_p; /* Bit n = Projektpruefung von Miniserver n wartet */
    int aktiv;        /* Nummer des laufenden Laufs, 0 = keiner */
    int art;          /* was aktiv laeuft: FM_BKPLAN_BACKUP oder FM_BKPLAN_PROJEKT */
} fm_bkplan_t;

enum { FM_BKPLAN_BACKUP = 0, FM_BKPLAN_PROJEKT = 1 };

enum {
    FM_BKPLAN_GESTARTET = 0,   /* nichts lief, der Auftrag ist sofort dran */
    FM_BKPLAN_EINGEREIHT,      /* ein anderer Lauf ist dran, dieser wartet */
    FM_BKPLAN_SCHON,           /* laeuft schon oder wartet schon */
    FM_BKPLAN_NICHTS           /* Miniserver nicht eingerichtet */
};

/* msno 0 = alle eingerichteten (belegt: Bit n = Miniserver n eingerichtet) */
int  fm_bkplan_wunsch(fm_bkplan_t *p, int msno, uint16_t belegt);
/* wie fm_bkplan_wunsch fuer die Art art */
int  fm_bkplan_wunsch_art(fm_bkplan_t *p, int art, int msno, uint16_t belegt);
/* wie fm_bkplan_wunsch_art, aber ein gerade laufender Miniserver dieser Art
 * wird fuer danach eingereiht (Auftrag waehrend seines Laufs, sofort erneut) */
int  fm_bkplan_erneut(fm_bkplan_t *p, int art, int msno, uint16_t belegt);
/* zuerst wartende Projektpruefungen, dann Backups, jeweils die kleinste
 * Nummer; setzt art. 0, wenn nichts wartet oder schon einer laeuft */
int  fm_bkplan_naechster(fm_bkplan_t *p);
void fm_bkplan_fertig(fm_bkplan_t *p);
int  fm_bkplan_laeuft(const fm_bkplan_t *p);   /* aktiv oder etwas wartet */

#endif
