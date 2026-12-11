/* Verbindungswaechter im Geraet (fm_core/fm_wa.h): 15 Minuten ohne jede
 * HTTP-Antwort von Server oder Miniserver -> Neustart, LAN und WLAN. */
#ifndef FM_WAECHTER_H
#define FM_WAECHTER_H
#include "cJSON.h"

void fm_waechter_start(void);          /* fm_agent_start; meldet einen Neustart durch den Waechter */
void fm_waechter_ok(void);             /* fm_http: eine Antwort kam (Status > 0), aus jedem Task */
void fm_waechter_status(cJSON *o);     /* {waechter: {ohne_antwort_s}} */

#endif
