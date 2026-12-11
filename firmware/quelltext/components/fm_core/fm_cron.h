/* Port von FM::Cron::due fuer das Gateway (Spec 2026-10-06-esp32-p2-backup,
 * 3.1). Ortszeit = UTC + offset_s (Versatz des Miniservers). */
#ifndef FM_CRON_H
#define FM_CRON_H

/* 1, wenn seit zuletzt ein passender Zeitpunkt lag (hoechstens zwei Tage
 * zurueck); zuletzt < 0 (unbekannt) oder ungueltiger Ausdruck: 0. */
int fm_cron_due(const char *ausdruck, long long jetzt, long long zuletzt, int offset_s);

#endif
