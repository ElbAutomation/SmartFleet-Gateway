/* Puffer des Kerns fuer die Projektdatei (Ring, Zustaende, Kopf). Vorgabe ist
 * calloc/free; das Geraet setzt beim Start PSRAM-Funktionen
 * (fm_agent_start) - malloc braechte alles unter 16 KB in den knappen
 * internen RAM (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL). Ausdruecklich gesetzt
 * statt ueber schwache Symbole: die hingen davon ab, dass die starke Datei
 * mitgelinkt wird (Abschlusspruefung P3a). */
#ifndef FM_GROSS_H
#define FM_GROSS_H
#include <stddef.h>

void *fm_gross_calloc(size_t n);
void  fm_gross_frei(void *p);
/* NULL setzt die Vorgabe zurueck */
void  fm_gross_setzen(void *(*calloc_fn)(size_t n), void (*frei_fn)(void *p));

#endif
