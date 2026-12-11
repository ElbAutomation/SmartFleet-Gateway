/* Fernwartungssitzung im Geraet (Spec 2026-10-11-esp32-p4b-fernwartung, 7, 15):
 * Auftrag rpc_open, eigener Poll-Task waehrend der Sitzung, die Seite des
 * Geraets ueber web, RAM-Ringlog fuer das Protokoll, lokaler Riegel. Die Sitzung lebt nur
 * im RAM; ein Neustart beendet sie. */
#ifndef FM_RPC_GERAET_H
#define FM_RPC_GERAET_H
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

void fm_rpc_ringlog_start(void);                               /* so frueh wie moeglich in app_main */
int  fm_rpc_job_open(const cJSON *job, char *r, size_t cap);   /* Auftrag rpc_open: 1 ok, 0 failed (r = Code) */
int  fm_rpc_riegel(void);                                      /* 1 = Fernwartung erlaubt */
int  fm_rpc_riegel_setzen(int erlaubt);                        /* 0 ok, -1 kein Passwort, -2 Speicher */
void fm_rpc_passwort_geaendert(void);                          /* offene Sitzung endet mit passwort_geaendert */
void fm_rpc_vor_neustart(void);                                /* offene Sitzung endet mit neustart; wartet bis 5 s auf die Meldung */
void fm_rpc_stand(cJSON *o);                                   /* {gesetzt, erlaubt, sitzung:{offen, seit, ablauf}} */

/* Seite des Geraets in der Fernwartung (Spec 15) */
typedef struct { const char *pfad; const uint8_t *daten; size_t groesse; } fm_rpc_datei_t;
void fm_rpc_dateien_setzen(const fm_rpc_datei_t *d, int n);     /* index.html, app.js, fwpw.js (fm_web beim Start) */
const char *fm_rpc_fern_token(void);                           /* X-FM-Fern fuer Loopback, Hex 64 */
void fm_rpc_neustart_nach_antwort(void);                       /* Handler in der Fernwartung: neu starten erst nach der Antwort */
int  fm_rpc_pass_k_oeffnen(const char *b64, char *out, size_t cap);  /* pass_k mit K; 0 ok, -1 Format/kein K, -2 Tag */

/* Konfigurationsmenue der Seite (Spec 13): dieselben Funktionen ohne Sitzung */
cJSON *fm_rpc_log_tail(size_t max);                            /* {text}; NULL ohne Speicher */
int  fm_rpc_netz_starten(void);                                /* 0 gestartet, -1 belegt, -2 kein Speicher */
void fm_rpc_netz_stand(cJSON *o);                              /* {laeuft, [zeit, ergebnis]} wie net.diag */

#endif
