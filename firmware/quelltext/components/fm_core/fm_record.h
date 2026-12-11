/* Datensatz, Meldungen des Message Centers und Geraetebaum - wie
 * FM::Collect::build_record, FM::Collect::ms_message_events und
 * FM::Miniserver::parse_status_xml. */
#ifndef FM_RECORD_H
#define FM_RECORD_H
#include <stddef.h>
#include "cJSON.h"

/* lb und ms werden uebernommen (NULL = leer). Leere Strings entfallen. */
cJSON *fm_record_build(long long now, cJSON *lb, cJSON *ms,
                       const char *name, const char *version, const char *id);

/* Liefert die Meldungen {src, sev, msg[, room][, detail]}: je offenem Eintrag
 * eine ms_message, je verschwundenem eine ms_message_ok. *seen_new: neue
 * Merkliste {uuid: {titel}}. */
cJSON *fm_ms_message_events(const cJSON *entries, const cJSON *seen, const cJSON *rooms, cJSON **seen_new);

/* {tag, attrs, children} oder NULL bei kaputtem XML. */
cJSON *fm_status_xml_parse(const char *xml, size_t len);

#endif
