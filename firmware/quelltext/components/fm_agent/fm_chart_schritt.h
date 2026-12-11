/* Charts, Systemwerte und Elementpruefung im Geraet (Spec 2026-10-09-esp32-p3b-charts). */
#ifndef FM_CHART_SCHRITT_H
#define FM_CHART_SCHRITT_H
#include "cJSON.h"

void fm_chart_init(void);
void fm_chart_sync(const cJSON *ans);
void fm_chart_schritt(long long now);
void fm_chart_status(cJSON *o);   /* {chart: {stack_min, schritt_ts}} */

#endif
