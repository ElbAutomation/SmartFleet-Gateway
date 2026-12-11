/* Verbindungswaechter (2026-10-09): Neustart, wenn so lange weder der Server
 * noch ein Miniserver geantwortet hat. Faellt nur der Server beim Hoster aus,
 * antwortet der Miniserver weiter; erst wenn beides schweigt, ist sehr
 * wahrscheinlich das eigene Netz tot (Befund: haengender W5500 im LAN-Betrieb,
 * fuer den es keinen Waechter gab). Rein, ohne Sperre; Zeit = Laufzeit in s. */
#ifndef FM_WA_H
#define FM_WA_H

#define FM_WA_GRENZE_S 900

typedef struct { long long letzte_ok; } fm_wa_t;

void fm_wa_start(fm_wa_t *w, long long jetzt);
void fm_wa_ok(fm_wa_t *w, long long jetzt);                 /* eine Antwort kam (HTTP-Status > 0) */
/* 1 = Neustart faellig. Nicht scharf (nicht gekoppelt, Einrichtungsmodus):
 * nie faellig, und die Frist beginnt neu */
int  fm_wa_pruefen(fm_wa_t *w, long long jetzt, int scharf);
/* HTTP-Status fuer den Aufrufer aus dem Ergebnis von esp_http_client_perform:
 * ohne Fehler der Status, nach einem Fehler 0 - ausser bei 401. Den beendet
 * der Client als Fehler (keine Wiederholung der Anmeldung), der Miniserver hat
 * aber geantwortet. */
int  fm_wa_status(int perform_ok, int code);

#endif
