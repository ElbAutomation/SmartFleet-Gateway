/* Selbsttest der Backup-Ablage, wie FM::Selftest im Plugin: Der Server nennt
 * im Sollzustand (desired.selftest.url) die URL einer Pruefdatei in seiner
 * Ablage. Das Gateway ruft sie von aussen ab und meldet den Statuscode beim
 * naechsten Sync. Erst ein gemeldetes 403 bestaetigt dem Server, dass die
 * Ablage gesperrt ist - vorher lehnt er Backups und Projektdateien mit 409
 * ab (guard_unconfirmed). Ohne Netz und ohne Uhr - auf dem Host getestet in
 * tests/esp32/t_selftest.c. */
#ifndef FM_SELFTEST_H
#define FM_SELFTEST_H
#include <stddef.h>
#include "cJSON.h"

#define FM_SELFTEST_ABSTAND_S 86400   /* hoechstens einmal am Tag, wie das Plugin */
#define FM_SELFTEST_WIEDERHOLEN_S 3600   /* ohne Antwort erst nach einer Stunde wieder */

/* 1, wenn url mit http(s):// beginnt und unterhalb von "<basis>/" liegt. Der
 * Server soll das Gateway nicht beliebige Adressen abrufen lassen koennen. */
int fm_selftest_erlaubt(const char *basis, const char *url);

/* 1, wenn ein Selbsttest faellig ist: noch nie (last 0), laenger als
 * FM_SELFTEST_ABSTAND_S her oder die Uhr steht vor dem letzten Lauf. */
int fm_selftest_faellig(long long last, long long now);

/* desired.selftest.url nach out. 0 ok, -1 ohne (leere) URL oder zu lang. */
int fm_selftest_url(const cJSON *desired, char *out, size_t cap);

#endif
