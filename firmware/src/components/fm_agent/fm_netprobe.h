/* Probezeit nach einer Netzaenderung ohne Taster (fm_core/fm_netz.h): bleibt
 * jede HTTP-Antwort von Server und Miniserver 5 Minuten aus, gilt wieder die
 * bisherige Konfiguration. */
#ifndef FM_NETPROBE_H
#define FM_NETPROBE_H
#include "cJSON.h"
#include "fm_netz.h"

void fm_netprobe_start(void);                     /* fm_agent_start: Probe aus dem NVS, Meldung nach einem Rueckfall */
void fm_netprobe_ok(void);                        /* fm_waechter_ok: eine Antwort kam, aus jedem Task */
void fm_netprobe_status(cJSON *o);                /* {netzprobe: {laeuft, rest_s, ergebnis, dauer_s}} */
int  fm_netprobe_uebernehmen(const fm_netcfg_t *c);   /* NVS schreiben; den Neustart macht der Aufrufer. 0 ok */
void fm_netprobe_abbrechen(void);                 /* Uebernehmen ueber das Einrichtungs-WLAN: ohne Rueckfall */

#endif
