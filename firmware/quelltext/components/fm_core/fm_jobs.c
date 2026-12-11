#include "fm_jobs.h"
#include "fm_meldung.h"
#include <stdio.h>
#include <string.h>

/* Meldung des laufenden Handlers - fm_jobs_run() laeuft nur im Sync-Task. */
static cJSON *s_m;

void fm_jobs_meldung(char *result, size_t cap, cJSON *m)
{
    cJSON_Delete(s_m);
    s_m = m;
    fm_m_text(m, result, cap);
}

cJSON *fm_jobs_run(const cJSON *jobs, const fm_job_handler_t *h, size_t nh)
{
    cJSON *acks = cJSON_CreateArray();
    if (!cJSON_IsArray(jobs)) return acks;
    const cJSON *job;
    cJSON_ArrayForEach(job, jobs) {
        const cJSON *t = cJSON_GetObjectItemCaseSensitive(job, "type");
        const char *typ = cJSON_IsString(t) ? t->valuestring : "";
        fm_job_fn fn = NULL;
        for (size_t i = 0; i < nh && *typ; i++) if (!strcmp(h[i].type, typ)) { fn = h[i].fn; break; }
        char result[256] = "";
        int ok = 0;
        cJSON_Delete(s_m);
        s_m = NULL;
        if (!fn) fm_jobs_meldung(result, sizeof result, fm_m("job_unbekannt", 0));
        else ok = fn(job, result, sizeof result);
        cJSON *a = cJSON_CreateObject();
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(job, "id");
        cJSON_AddItemToObject(a, "job", id ? cJSON_Duplicate(id, 1) : cJSON_CreateNull());
        cJSON_AddStringToObject(a, "status", ok ? "ok" : "failed");
        cJSON_AddStringToObject(a, "result", result);
        if (s_m) {
            cJSON_AddStringToObject(a, "code", cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(s_m, "code")));
            const cJSON *w = cJSON_GetObjectItemCaseSensitive(s_m, "args");
            if (cJSON_IsArray(w)) cJSON_AddItemToObject(a, "args", cJSON_Duplicate(w, 1));
            cJSON_Delete(s_m);
            s_m = NULL;
        }
        cJSON_AddItemToArray(acks, a);
    }
    return acks;
}
