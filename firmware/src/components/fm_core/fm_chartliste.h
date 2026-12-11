/* Listen der Sync-Antwort fuer Charts, Systemwerte und Elementpruefung (Spec
 * 2026-10-09-esp32-p3b-charts, 3): Pruefung wie auswahl_speichern,
 * anforderungen_speichern und pruefung_speichern des Plugins, dazu
 * Generationen fuer Reste. Ohne Sperre - der Aufrufer schuetzt. */
#ifndef FM_CHARTLISTE_H
#define FM_CHARTLISTE_H
#include <stddef.h>
#include "cJSON.h"
#include "fm_chart.h"
#include "fm_gross.h"

#define FM_CL_TYPEN_MAX 500   /* LISTE_MAX der Elementpruefung */

typedef struct { int msno; char b[65]; char o[FM_CH_NAME]; } fm_cl_wert_t;
typedef struct { int msno; char b[65]; char typ[81]; } fm_cl_typ_t;

/* -1: kein Array (Feld fehlt - Liste unveraendert lassen) oder kein Speicher;
 * sonst Zahl der gueltigen Eintraege, *out mit fm_gross_calloc (NULL bei 0) */
int  fm_cl_werte(const cJSON *arr, fm_cl_wert_t **out);
int  fm_cl_typen(const cJSON *arr, fm_cl_typ_t **out);

typedef struct { void *e; size_t n, groesse; unsigned gen; } fm_cl_liste_t;
/* ersetzt die Liste (gibt die alte frei), naechste Generation */
void  fm_cl_setzen(fm_cl_liste_t *l, void *e, size_t n, size_t groesse);
/* Rest behalten, nur wenn die Generation noch gen_vorher ist; 1 = angewandt */
int   fm_cl_behalten(fm_cl_liste_t *l, unsigned gen_vorher, const unsigned char *behalten);
/* Kopie fuer die Arbeit ohne Sperre (fm_gross_frei); NULL bei leerer Liste */
void *fm_cl_kopie(const fm_cl_liste_t *l, size_t *n, unsigned *gen);

#endif
