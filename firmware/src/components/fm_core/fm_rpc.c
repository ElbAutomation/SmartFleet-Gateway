/* Fernwartungssitzung des Gateways (Spec 2026-10-11-esp32-p4b-fernwartung) */
#include "fm_rpc.h"
#include "fm_b64.h"
#include <stdio.h>
#include <string.h>
#include <sodium.h>

int fm_rpc_hmac_hex(const uint8_t k[32], const char *nonce, const char *geraet, const char *zweck,
                    const char *ts, char hex[65])
{
    if (!k || !nonce || !geraet || !zweck || !ts) return -1;
    crypto_auth_hmacsha256_state st;
    uint8_t mac[32];
    const char *teile[4] = { nonce, geraet, zweck, ts };
    crypto_auth_hmacsha256_init(&st, k, 32);
    for (int i = 0; i < 4; i++) {
        if (i) crypto_auth_hmacsha256_update(&st, (const uint8_t *)"\n", 1);
        crypto_auth_hmacsha256_update(&st, (const uint8_t *)teile[i], strlen(teile[i]));
    }
    crypto_auth_hmacsha256_final(&st, mac);
    sodium_bin2hex(hex, 65, mac, 32);
    sodium_memzero(&st, sizeof st);
    return 0;
}

static int abgelehnt(char *code, size_t cap, const char *c)
{
    snprintf(code, cap, "%s", c);
    return -1;
}

int fm_rpc_oeffnen_pruefen(const cJSON *job, int riegel, const uint8_t *k, const char *geraet,
                           long long jetzt, fm_rpc_sitzung_t *s, char *code, size_t cap)
{
    memset(s, 0, sizeof *s);
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(job, "id");
    const cJSON *p = cJSON_GetObjectItemCaseSensitive(job, "payload");
    const cJSON *nonce = cJSON_GetObjectItemCaseSensitive(p, "nonce");
    const cJSON *ts = cJSON_GetObjectItemCaseSensitive(p, "ts");
    const cJSON *antwort = cJSON_GetObjectItemCaseSensitive(p, "antwort");
    char tss[24];
    if (cJSON_IsNumber(ts) && ts->valuedouble >= 0) snprintf(tss, sizeof tss, "%lld", (long long)ts->valuedouble);
    else if (cJSON_IsString(ts) && ts->valuestring[0] && strspn(ts->valuestring, "0123456789") == strlen(ts->valuestring)
             && strlen(ts->valuestring) < sizeof tss) snprintf(tss, sizeof tss, "%s", ts->valuestring);
    else tss[0] = 0;
    if (!cJSON_IsNumber(id) || !cJSON_IsString(nonce) || !nonce->valuestring[0] || !tss[0]
        || !cJSON_IsString(antwort) || !antwort->valuestring[0] || !geraet || !geraet[0])
        return abgelehnt(code, cap, "auftrag_unvollstaendig");
    if (!riegel) return abgelehnt(code, cap, "riegel_geschlossen");
    if (!k) return abgelehnt(code, cap, "kein_tunnelpasswort");
    if (jetzt - atoll(tss) > FM_RPC_FENSTER) return abgelehnt(code, cap, "zeitfenster_abgelaufen");

    char hex[65];
    uint8_t soll[32], ist[32];
    fm_rpc_hmac_hex(k, nonce->valuestring, geraet, "rpc_open", tss, hex);
    sodium_hex2bin(soll, 32, hex, 64, NULL, NULL, NULL);
    size_t n = 0;
    int lesbar = strlen(antwort->valuestring) == 64
                 && sodium_hex2bin(ist, 32, antwort->valuestring, 64, NULL, &n, NULL) == 0 && n == 32;
    int gleich = lesbar && sodium_memcmp(soll, ist, 32) == 0;
    sodium_memzero(hex, sizeof hex);
    if (!gleich) return abgelehnt(code, cap, "hmac_falsch");

    const cJSON *dauer = cJSON_GetObjectItemCaseSensitive(p, "dauer");
    s->id = (long long)id->valuedouble;
    s->ablauf = (cJSON_IsString(dauer) && !strcmp(dauer->valuestring, "dauerhaft")) ? 0 : jetzt + FM_RPC_LAUFZEIT;
    s->offen = 1;
    code[0] = 0;
    return 0;
}

int fm_rpc_abgelaufen(fm_rpc_sitzung_t *s, long long jetzt)
{
    if (!s->offen || s->ablauf == 0 || jetzt < s->ablauf) return 0;
    fm_rpc_beenden(s, "zeitlimit");
    return 1;
}

void fm_rpc_beenden(fm_rpc_sitzung_t *s, const char *grund)
{
    s->offen = 0;
    if (!s->ende[0]) snprintf(s->ende, sizeof s->ende, "%s", grund ? grund : "");
}

/* Seit 2026-10-15 (Spec 15.2): die Fernwartung ist die Seite des Geraets.
 * web ruft deren Endpunkte ueber Loopback auf, web.dateien/web.datei liefern
 * index.html und app.js. Passwoerter bewusst ohne Pfad. */
static const char *const METHODEN[] = { "web", "web.dateien", "web.datei" };

int fm_rpc_methode_bekannt(const char *m)
{
    if (!m) return 0;
    for (size_t i = 0; i < sizeof METHODEN / sizeof *METHODEN; i++)
        if (!strcmp(m, METHODEN[i])) return 1;
    return 0;
}

/* Pfade der Fernwartung; Fixture tests/fixtures/fern_pfade.json, FM\Rpc::FERN_PFADE */
/* seit 2026-10-15 auch Fernwartungs-Passwort, Riegel und Tresor (wie beim LoxBerry); das Admin-Passwort nie */
static const char *const FERN_GET[] = { "status", "miniserver", "netz", "protokoll", "netzpruefung", "fernwartung", "wlan/scan",
                                        "fernwartung/passwort" };
static const char *const FERN_POST[] = { "miniserver", "miniserver/test", "netz", "netzpruefung", "neustart", "geraet",
                                         "fernwartung/passwort", "fernwartung/riegel", "tresor", "update" };

int fm_fern_erlaubt(const char *m, const char *pfad)
{
    if (!m || !pfad) return 0;
    const char *const *l;
    size_t n;
    if (!strcmp(m, "GET")) { l = FERN_GET; n = sizeof FERN_GET / sizeof *FERN_GET; }
    else if (!strcmp(m, "POST")) { l = FERN_POST; n = sizeof FERN_POST / sizeof *FERN_POST; }
    else return 0;
    for (size_t i = 0; i < n; i++)
        if (!strcmp(pfad, l[i])) return 1;
    return 0;
}

int fm_fern_stueck(const uint8_t *d, size_t groesse, size_t ab, char *out, size_t cap, size_t *ende)
{
    if (ab > groesse) return -1;
    size_t n = groesse - ab > FM_FERN_STUECK ? FM_FERN_STUECK : groesse - ab;
    if (fm_b64_encode(d + ab, n, out, cap) < 0) return -1;   /* liefert die Laenge, nicht 0 */
    *ende = ab + n;
    return 0;
}

/* ganze Zahl in [lo, hi] */
static int zahl_in(const cJSON *v, double lo, double hi)
{
    return cJSON_IsNumber(v) && v->valuedouble >= lo && v->valuedouble <= hi
           && v->valuedouble == (double)(long long)v->valuedouble;
}

int fm_rpc_params_ok(const char *m, const cJSON *p)
{
    if (!fm_rpc_methode_bekannt(m)) return 0;
    if (p && !cJSON_IsObject(p)) return 0;
    if (!strcmp(m, "web")) {
        const cJSON *mm = cJSON_GetObjectItemCaseSensitive(p, "m"), *pf = cJSON_GetObjectItemCaseSensitive(p, "pfad");
        const cJSON *r = cJSON_GetObjectItemCaseSensitive(p, "rumpf");
        if (!cJSON_IsString(mm) || !cJSON_IsString(pf) || !fm_fern_erlaubt(mm->valuestring, pf->valuestring)) return 0;
        if (!strcmp(mm->valuestring, "GET")) return r == NULL;
        if (r && !cJSON_IsObject(r)) return 0;
        if (r) {
            char *t = cJSON_PrintUnformatted(r);
            size_t n = t ? strlen(t) : (size_t)-1;
            cJSON_free(t);
            if (n > FM_FERN_RUMPF_MAX) return 0;
        }
        return 1;
    }
    if (!strcmp(m, "web.datei")) {
        const cJSON *pf = cJSON_GetObjectItemCaseSensitive(p, "pfad");
        return cJSON_IsString(pf) && (!strcmp(pf->valuestring, "index.html") || !strcmp(pf->valuestring, "app.js") || !strcmp(pf->valuestring, "fwpw.js"))
               && zahl_in(cJSON_GetObjectItemCaseSensitive(p, "ab"), 0, 16 * 1024 * 1024);
    }
    return 1;
}

int fm_rpc_antwort_lesen(const char *json, size_t len, fm_rpc_antwort_t *an)
{
    cJSON *j = cJSON_ParseWithLength(json, len);
    int rc = fm_rpc_antwort_aus(j, an);
    cJSON_Delete(j);
    return rc;
}

int fm_rpc_antwort_aus(const cJSON *j, fm_rpc_antwort_t *an)
{
    memset(an, 0, sizeof *an);
    an->intervall = 20;
    if (!cJSON_IsObject(j)) return -1;
    const cJSON *iv = cJSON_GetObjectItemCaseSensitive(j, "intervall");
    if (cJSON_IsNumber(iv) && iv->valuedouble >= 1)
        an->intervall = iv->valuedouble > 60 ? 60 : (int)iv->valuedouble;   /* 1 s mit offenem Tab (Spec 15.3) */
    const cJSON *ende = cJSON_GetObjectItemCaseSensitive(j, "ende");
    if (cJSON_IsString(ende) && ende->valuestring[0]) {
        snprintf(an->ende, sizeof an->ende, "%s", ende->valuestring);
        return 0;
    }
    const cJSON *a;
    cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(j, "aufrufe")) {
        if (an->n >= FM_RPC_MAX_AUFRUFE) break;
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(a, "id");
        const cJSON *m = cJSON_GetObjectItemCaseSensitive(a, "m");
        if (!cJSON_IsNumber(id) || !cJSON_IsString(m) || !m->valuestring[0]
            || strlen(m->valuestring) >= sizeof an->a[0].m) continue;
        fm_rpc_aufruf_t *z = &an->a[an->n++];
        z->id = (long long)id->valuedouble;
        snprintf(z->m, sizeof z->m, "%s", m->valuestring);
        const cJSON *p = cJSON_GetObjectItemCaseSensitive(a, "p");
        z->p = p ? cJSON_Duplicate(p, 1) : NULL;
    }
    return 0;
}

void fm_rpc_antwort_frei(fm_rpc_antwort_t *an)
{
    for (int i = 0; i < an->n; i++) cJSON_Delete(an->a[i].p);
    an->n = 0;
}

char *fm_rpc_anfrage(const fm_rpc_sitzung_t *s, const char *fehler, cJSON *ergebnisse)
{
    cJSON *b = cJSON_CreateObject();
    if (!b) { cJSON_Delete(ergebnisse); return NULL; }
    cJSON_AddNumberToObject(b, "sitzung", (double)s->id);
    cJSON_AddNumberToObject(b, "ablauf", (double)s->ablauf);
    if (fehler && fehler[0]) cJSON_AddStringToObject(b, "fehler", fehler);
    else if (!s->offen && s->ende[0]) cJSON_AddStringToObject(b, "ende", s->ende);
    cJSON_AddItemToObject(b, "ergebnisse", ergebnisse ? ergebnisse : cJSON_CreateArray());
    char *t = cJSON_PrintUnformatted(b);
    cJSON_Delete(b);
    return t;
}

cJSON *fm_rpc_ergebnis_fehler(long long id, const char *code)
{
    cJSON *e = cJSON_CreateObject();
    cJSON_AddNumberToObject(e, "id", (double)id);
    cJSON_AddBoolToObject(e, "ok", 0);
    cJSON_AddStringToObject(e, "fehler", code);
    return e;
}

cJSON *fm_rpc_ergebnis_ok(long long id, cJSON *daten)
{
    char *t = daten ? cJSON_PrintUnformatted(daten) : NULL;
    size_t n = t ? strlen(t) : 0;
    cJSON_free(t);
    if (!t || n > FM_RPC_DATEN_MAX) {
        const char *code = !daten || !t ? "speicher" : "zu_gross";
        cJSON_Delete(daten);
        return fm_rpc_ergebnis_fehler(id, code);
    }
    cJSON *e = cJSON_CreateObject();
    cJSON_AddNumberToObject(e, "id", (double)id);
    cJSON_AddBoolToObject(e, "ok", 1);
    cJSON_AddItemToObject(e, "daten", daten);
    return e;
}
