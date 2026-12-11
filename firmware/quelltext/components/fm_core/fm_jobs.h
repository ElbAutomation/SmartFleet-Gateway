/* Auftragsschleife wie FM::Jobs::run_jobs: eine Quittung je Auftrag, ein
 * unbekannter Typ wird mit "unbekannter Auftragstyp" abgelehnt. Der Job-Katalog
 * ist eine Allowlist im Agent, keine Sprache. */
#ifndef FM_JOBS_H
#define FM_JOBS_H
#include <stddef.h>
#include "cJSON.h"

typedef int (*fm_job_fn)(const cJSON *job, char *result, size_t cap);  /* 1 ok, 0 failed */
typedef struct { const char *type; fm_job_fn fn; } fm_job_handler_t;

/* Array {job, status, result[, code, args]}; jobs NULL oder kein Array: leeres Array. */
cJSON *fm_jobs_run(const cJSON *jobs, const fm_job_handler_t *h, size_t nh);

/* Im Handler: Rueckmeldung mit Code (fm_meldung.h). Schreibt den deutschen
 * Text nach result, Code und Werte gehen in die Quittung. Uebernimmt m. */
void fm_jobs_meldung(char *result, size_t cap, cJSON *m);

#endif
