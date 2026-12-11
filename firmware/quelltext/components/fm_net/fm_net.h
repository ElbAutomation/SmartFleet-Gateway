/* Netz, Zustaende und Einrichtungs-WLAN (Spec P1a, Abschnitte 2 und 3).
 *
 * S1 unkonfiguriert: nur Einrichtungs-WLAN, dauerhaft.
 * S2 Netz eingerichtet, Stufe 2 offen; S3 Betrieb: Kundennetz (WLAN oder LAN).
 * Das Einrichtungs-WLAN oeffnet sich bei Netzausfall NICHT von selbst - sonst
 * stuende nach jedem Router-Neustart ein WLAN mit Standard-Passwort im Raum. */
#ifndef FM_NET_H
#define FM_NET_H
#include <stddef.h>
#include "fm_nvs.h"

typedef enum { FM_S1 = 1, FM_S2 = 2, FM_S3 = 3 } fm_stufe_t;

#define FM_AP_PASSWORT "smartfleet"
#define FM_AP_TASTER_SEKUNDEN (15 * 60)

fm_stufe_t  fm_state_stufe(void);
int         fm_state_stufe2_abschliessen(void);

int         fm_net_start(void);
/* Bei laufendem Einrichtungs-WLAN. fehler: "nicht_gefunden", "passwort",
 * "verbindung", "zeit", "kein_lan", "ungueltig". 0 ok. */
int         fm_net_test(const fm_netcfg_t *c, char *ip, size_t cap, char *fehler, size_t fcap, int timeout_s);
int         fm_net_ap_offen(void);
int         fm_net_ap_rest_s(void);              /* Sekunden bis zum Schliessen, -1 = dauerhaft */
void        fm_net_ap_oeffnen_fuer(int sekunden);
int         fm_net_hat_netz(void);
int         fm_net_ip(char *out, size_t cap);    /* 0 ok */
int         fm_net_rssi(int *dbm);               /* 0 ok, nur WLAN */
int         fm_net_ist_wlan(void);               /* 1 Betrieb ueber WLAN, 0 ueber LAN */
const char *fm_net_ap_ssid(void);                /* "SmartFleet-XXXX" */
const char *fm_net_mdns_name(void);              /* "smartfleet-xxxx" */
int         fm_net_hat_lan_hardware(void);
void        fm_dns_starten(void);               /* Captive Portal, nur bei offenem Einrichtungs-WLAN */
/* Sichtbare Netze als [{ssid, rssi, offen}], staerkstes zuerst, ohne Doppel. 0 ok. */
struct cJSON;
int         fm_net_scan(struct cJSON *liste);
void        fm_net_werksreset(void);
/* Nur Entwicklungs-Builds: WLAN trennen und erst nach sekunden neu verbinden. */
void        fm_net_dev_pause(int sekunden);

#endif
