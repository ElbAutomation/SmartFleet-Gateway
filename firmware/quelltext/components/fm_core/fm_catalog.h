/* Was gesammelt wird und wie die Antwort zu lesen ist - wie FM::Catalog und
 * FM::Miniserver::ll_value/parse_value. Reine Daten, kein Netz. */
#ifndef FM_CATALOG_H
#define FM_CATALOG_H
#include <stddef.h>
#include "cJSON.h"

typedef struct {
    const char *key;
    const char *path;   /* "DEVICEMONITOR" = /jdev/sps/io/<uuid>/all aus dem Inventar */
    const char *pick;
    int hist;
    int def;            /* in der Vorgabeauswahl */
} fm_metric_t;

size_t fm_catalog_ms(const fm_metric_t **table);
/* wanted NULL oder kein Array: Vorgaben; sonst nach Schluessel. Anzahl. */
size_t fm_catalog_select(const cJSON *wanted, const fm_metric_t **sel, size_t cap);
int fm_ll_value(const char *raw, char *out, size_t cap);           /* 1 gefunden */
int fm_parse_value(const char *pick, const char *raw, double *v);  /* 1 ok */

#endif
