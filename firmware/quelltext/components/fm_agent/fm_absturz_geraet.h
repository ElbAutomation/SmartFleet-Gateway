/* Absturz-Aufzeichnung (2026-10-12), siehe fm_absturz_geraet.c */
#ifndef FM_ABSTURZ_GERAET_H
#define FM_ABSTURZ_GERAET_H

/* Nach fm_rpc_ringlog_start: schreibt einen aufgezeichneten Absturz ins Protokoll */
void fm_absturz_beim_start(void);
void fm_absturz_melden(void);   /* nach fm_agent_start: Meldung an den Server nach Panik, Watchdog, Unterspannung */

#endif
