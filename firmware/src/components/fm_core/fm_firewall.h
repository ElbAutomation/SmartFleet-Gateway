/* Application Firewall des Miniservers (ab Firmware 17.3.11.12): HTTP 429 mit
 * Retry-After fuer ALLE Anfragen einer IP, ausgeloest durch Antworten mit 404.
 * Gegenstueck zu FM::Firewall im Plugin, dieselben Regeln: die Zeit abwarten
 * und dieselbe Anfrage wiederholen, aber hoechstens FM_FW_BUDGET_S je
 * Miniserver und Lauf. */
#ifndef FM_FIREWALL_H
#define FM_FIREWALL_H

#define FM_FW_BUDGET_S  300
#define FM_FW_VORGABE_S 60    /* 429 ohne brauchbares Retry-After */

/* Retry-After in Sekunden (mindestens 1); die Datumsform wird nicht gedeutet */
int fm_fw_wartezeit(const char *retry_after);
/* Sekunden, die jetzt zu warten sind (*rest sinkt), oder 0: das Budget reicht
 * nicht, aufhoeren - dann wird auch kein Teil abgesessen */
int fm_fw_warten(int *rest, const char *retry_after);

#endif
