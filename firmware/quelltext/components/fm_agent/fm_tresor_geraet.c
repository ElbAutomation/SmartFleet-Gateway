#include "fm_tresor_geraet.h"
#include "fm_tresor.h"
#include "fm_agent.h"
#include "fm_kopplung.h"
#include "fm_ms.h"
#include "fm_nvs.h"
#include "fm_rpc_geraet.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "mbedtls/aes.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sodium.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *TAG = "fm_tresor";
#define RUNDEN    600000
#define PW_MIN    10
#define PW_MAX    128

/* Zustand im RAM, Abbild der NVS-Eintraege t_optin, t_pin, t_korb, t_namen.
 * Alles hinter s_sperre: Sync-Task, Webserver und Ableitungs-Task greifen zu. */
static SemaphoreHandle_t s_sperre;
static StaticSemaphore_t s_sperre_puf;
static int s_optin;                 /* gueltige Zustimmung (Textversion 1) */
static long long s_optin_at;
static fm_tresor_pin_t s_pin;
static int s_pin_defekt;            /* t_pin vorhanden, aber unlesbar */
static int s_pin_abgelehnt;         /* letzter Schluessel des Servers abgelehnt */
static fm_tresor_korb_t s_korb;
static cJSON *s_namen;              /* NULL: der Server hat noch keine Namen geschickt */
static cJSON *s_gesendet;           /* der zuletzt gesendete vault-Rumpf (Quittung) */
static char *s_korb_alt, *s_namen_alt, *s_pin_alt;   /* zuletzt geschrieben: nur bei Aenderung schreiben */
static int s_gemeldet_abgelehnt, s_gemeldet_defekt;
/* Backups mit dem Passwort Tresor (Spec 2026-10-21-backup-tresor, 4.2): der
 * Server nimmt versiegelte Backups an (backup_siegel im letzten Poll) und
 * nimmt Passwoerter an (vault_eintraege fehlt oder 1). RAM - nach einem
 * Neustart gilt bis zum ersten Poll der alte Weg. */
static int s_siegel_server, s_eintraege = 1;

/* Ableitung von K */
static volatile int s_laeuft, s_prozent, s_fertig, s_fehler;

/* Die Sperre entsteht beim ersten Zugriff: der Webserver startet vor dem
 * Agent und koennte vor fm_tresor_start fragen (Review M9) */
static SemaphoreHandle_t sperre(void)
{
    static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    if (!s_sperre) {
        taskENTER_CRITICAL(&mux);
        if (!s_sperre) s_sperre = xSemaphoreCreateMutexStatic(&s_sperre_puf);
        taskEXIT_CRITICAL(&mux);
    }
    return s_sperre;
}
#define SPERREN()   xSemaphoreTake(sperre(), portMAX_DELAY)
#define FREIGEBEN() xSemaphoreGive(sperre())

static void zufall(void *ctx, uint8_t *p, size_t n) { (void)ctx; esp_fill_random(p, n); }
static int aes_ecb(void *ctx, const uint8_t key[32], const uint8_t in[16], uint8_t out[16])
{
    (void)ctx;
    mbedtls_aes_context a;
    mbedtls_aes_init(&a);
    int r = mbedtls_aes_setkey_enc(&a, key, 256) || mbedtls_aes_crypt_ecb(&a, MBEDTLS_AES_ENCRYPT, in, out);
    mbedtls_aes_free(&a);
    return r ? -1 : 0;
}
static const fm_tresor_mittel_t MITTEL = { zufall, aes_ecb, NULL };

/* ---- NVS ----------------------------------------------------------------- */

/* NULL: fehlt oder nicht lesbar; *defekt = 1 nur bei "vorhanden, aber nicht
 * lesbar" - ein Lesefehler ist kein fehlender Pin (Review M3) */
static char *nvs_text(const char *key, int *defekt)
{
    size_t n = 0;
    int rc = fm_nvs_get_blob(key, NULL, 0, &n);
    if (defekt) *defekt = rc == -2;
    if (rc != 0 || n == 0) return NULL;
    char *b = heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!b) b = malloc(n + 1);
    if (!b) return NULL;
    if (fm_nvs_get_blob(key, b, n, &n) != 0) { free(b); if (defekt) *defekt = 1; return NULL; }
    b[n] = 0;
    return b;
}

/* Kopie im PSRAM: der interne RAM ist waehrend eines Backups knapp (Tiefpunkt
 * 124-220 Byte), Chiffretexte und Abbilder brauchen bis zu rund 9 KB */
static char *psram_kopie(const char *s)
{
    size_t n = strlen(s) + 1;
    char *k = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!k) k = malloc(n);
    if (k) memcpy(k, s, n);
    return k;
}

/* schreibt nur, wenn sich der Text gegenueber dem letzten Stand geaendert hat;
 * der Stand gilt erst nach erfolgreichem Schreiben als gespeichert - sonst
 * versucht es der naechste Aufruf erneut (Review P4a, I2) */
static int nvs_text_setzen(const char *key, char *neu, char **alt)
{
    if (!neu) return -1;
    if (*alt && !strcmp(*alt, neu)) { cJSON_free(neu); return 0; }
    int rc = fm_nvs_set_blob(key, neu, strlen(neu));
    if (rc != 0) {
        ESP_LOGW(TAG, "%s nicht geschrieben", key);
    } else {
        free(*alt);
        *alt = psram_kopie(neu);
    }
    cJSON_free(neu);
    return rc;
}

/* t_fw = K(32) | Passwort (UTF-8, ohne NUL); 0 ok */
static int fw_lesen(uint8_t k[32], char pw[PW_MAX + 1])
{
    uint8_t b[32 + PW_MAX];
    size_t n = 0;
    int rc = -1;
    if (fm_nvs_get_blob("t_fw", b, sizeof b, &n) == 0 && n > 32) {
        if (k) memcpy(k, b, 32);
        if (pw) { memcpy(pw, b + 32, n - 32); pw[n - 32] = 0; }
        rc = 0;
    }
    sodium_memzero(b, sizeof b);
    return rc;
}

static int fw_gesetzt(void)
{
    size_t n = 0;
    return fm_nvs_get_blob("t_fw", NULL, 0, &n) == 0 && n > 32;
}

/* Nur K, fuer die Pruefung von rpc_open (P4b); 0 = Passwort gesetzt */
int fm_tresor_k(uint8_t k[32])
{
    return fw_lesen(k, NULL);
}

static int korb_speichern(void)  { return nvs_text_setzen("t_korb", fm_tresor_korb_json(&s_korb), &s_korb_alt); }
static void pin_speichern(void)  { nvs_text_setzen("t_pin", fm_tresor_pin_json(&s_pin), &s_pin_alt); }

static void pin_loeschen(void)
{
    fm_nvs_erase_key("t_pin");
    free(s_pin_alt);
    s_pin_alt = NULL;
    memset(&s_pin, 0, sizeof s_pin);
    s_pin_defekt = s_pin_abgelehnt = 0;
}

void fm_tresor_start(void)
{
    SPERREN();
    int defekt = 0;
    char *t = nvs_text("t_optin", NULL);
    cJSON *o = t ? cJSON_Parse(t) : NULL;
    s_optin = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "tv")) == FM_TRESOR_TEXTVERSION;
    s_optin_at = (long long)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "at"));
    cJSON_Delete(o);
    free(t);
    if ((t = nvs_text("t_pin", &defekt))) {
        if (fm_tresor_pin_aus_json(&s_pin, t) == 0) s_pin_alt = t;
        else { s_pin_defekt = 1; free(t); }
    } else if (defekt) {
        s_pin_defekt = 1;
    }
    if ((t = nvs_text("t_korb", NULL))) {
        if (fm_tresor_korb_aus_json(&s_korb, t) == 0) s_korb_alt = t;
        else free(t);   /* unlesbar: leer, beim naechsten Schreiben ersetzt */
    }
    if ((t = nvs_text("t_namen", NULL))) {
        s_namen = cJSON_Parse(t);
        if (cJSON_IsObject(s_namen)) s_namen_alt = t;
        else { cJSON_Delete(s_namen); s_namen = NULL; free(t); }
    }
    ESP_LOGI(TAG, "Zustimmung %d, Pin %s, Korb %d, Namen %s", s_optin, s_pin_defekt ? "defekt" : s_pin.belegt ? "ja" : "nein",
             s_korb.n, s_namen ? "ja" : "nein");
    FREIGEBEN();
}

/* ---- Sync ---------------------------------------------------------------- */

void fm_tresor_rumpf_erweitern(cJSON *body)
{
    SPERREN();
    cJSON_Delete(s_gesendet);
    s_gesendet = NULL;
    if (s_optin && !s_pin_defekt && s_eintraege) {   /* Spec 4: bei defektem Pin nichts senden (Review M2) */
        cJSON *r = fm_tresor_rumpf(&s_korb);
        if (r) {
            s_gesendet = cJSON_Duplicate(r, 1);
            cJSON_AddItemToObject(body, "vault", r);
        }
    }
    if (s_korb.widerruf) cJSON_AddNumberToObject(body, "vault_widerruf", 1);
    cJSON_AddNumberToObject(body, "backup_siegel", 1);
    FREIGEBEN();
}

void fm_tresor_antwort(const cJSON *ans)
{
    SPERREN();
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(ans, "vault");
    s_siegel_server = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(ans, "backup_siegel"))
        || cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(ans, "backup_siegel")) == 1;
    const cJSON *ve = cJSON_GetObjectItemCaseSensitive(ans, "vault_eintraege");
    s_eintraege = !(ve && (cJSON_IsFalse(ve) || (cJSON_IsNumber(ve) && ve->valuedouble == 0)));
    /* Gepinnt wird auch ohne Opt-in: die Backups brauchen den geprueften
     * Schluessel, das Opt-in betrifft nur die Passwoerter (wie FM::Vault). */
    if (cJSON_IsObject(v)) {
        if (s_pin_defekt) {
            if (!s_gemeldet_defekt++)
                fm_agent_meldung("warn", "vault", 0, fm_m("tresor_pin_defekt", 0));
        } else {
            fm_kopplung_t k;
            if (fm_kopplung_laden(&k) == 0) {
                int g = 0;
                fm_pin_erg_t e = fm_tresor_pin_pruefen(&s_pin, k.site, v, &g);
                if (e == FM_PIN_GEPINNT) { fm_tresor_leeren(&s_korb); korb_speichern(); }
                if (g) pin_speichern();
                if (e == FM_PIN_IDENTITAET || e == FM_PIN_SIGNATUR) {
                    s_pin_abgelehnt = 1;
                    if (!s_gemeldet_abgelehnt++)
                        fm_agent_meldung("warn", "vault", 0, fm_m("tresor_abgelehnt", 0));
                } else if (e != FM_PIN_KEINER) {
                    s_pin_abgelehnt = 0;
                }
                sodium_memzero(&k, sizeof k);
            }
        }
    }
    const cJSON *ok = cJSON_GetObjectItemCaseSensitive(ans, "vault_ok");
    if (cJSON_IsArray(ok) && fm_tresor_quittung(&s_korb, ok, s_gesendet)) korb_speichern();
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(ans, "vault_widerruf_ok")) && s_korb.widerruf) {
        s_korb.widerruf = 0;
        korb_speichern();
    }
    const cJSON *nm = cJSON_GetObjectItemCaseSensitive(ans, "vault_namen");
    if (cJSON_IsObject(nm) && s_optin) {
        cJSON *n = fm_tresor_namen(nm);
        if (n) {
            cJSON_Delete(s_namen);
            s_namen = n;
            nvs_text_setzen("t_namen", cJSON_PrintUnformatted(n), &s_namen_alt);
        }
    }
    cJSON_Delete(s_gesendet);
    s_gesendet = NULL;
    FREIGEBEN();
}

/* einen Klartext einreihen, wenn er sich geaendert hat (unter der Sperre;
 * Versiegeln kostet einige Millisekunden je Eintrag) */
static void einreihen(const uint8_t seed[32], const uint8_t enc[32], const char *key, const char *klar)
{
    char hash[65];
    fm_tresor_hash(seed, klar, hash);
    if (!fm_tresor_soll_einreihen(&s_korb, key, hash)) return;
    size_t cap = fm_tresor_siegel_laenge(strlen(klar)) + 1;
    char *c = heap_caps_malloc(cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);   /* free() gibt es frei */
    if (!c) c = malloc(cap);
    if (!c) return;
    if (fm_tresor_versiegeln(&MITTEL, enc, (const uint8_t *)klar, strlen(klar), c, cap) != 0) { free(c); return; }
    if (fm_tresor_einreihen(&s_korb, key, c, s_pin.version, hash) == 0) ESP_LOGI(TAG, "%s eingereiht", key);
}

void fm_tresor_einreihen_alle(void)
{
    uint8_t seed[32], enc[32];
    size_t n = 0;
    /* ohne Zustimmung oder brauchbaren Pin nichts aus dem NVS lesen (Review M5) */
    SPERREN();
    int bereit = s_optin && !s_pin_defekt && !s_pin_abgelehnt && s_pin.belegt;
    FREIGEBEN();
    if (!bereit) return;
    if (fm_nvs_get_blob("seed", seed, sizeof seed, &n) != 0 || n != sizeof seed) return;
    char *klar = malloc(1024);
    fm_ms_t *ms = calloc(FM_MS_MAX, sizeof *ms);
    char pw[PW_MAX + 1];
    int pw_da = fw_lesen(NULL, pw) == 0;
    if (ms) fm_ms_laden(ms);
    SPERREN();
    int vorher = s_korb.n;
    char alt_hash[FM_TRESOR_MAX][65];
    for (int i = 0; i < s_korb.n; i++) snprintf(alt_hash[i], sizeof alt_hash[i], "%s", s_korb.e[i].hash);
    if (klar && ms && s_optin && !s_pin_defekt && !s_pin_abgelehnt && fm_tresor_pin_enc(&s_pin, enc) == 0) {
        if (pw_da && fm_tresor_tunnel_klartext(pw, klar, 1024) == 0) einreihen(seed, enc, "tunnel", klar);
        if (s_namen) {
            for (int i = 0; i < FM_MS_MAX; i++) {
                if (!ms[i].belegt || !ms[i].pass[0]) continue;
                char key[8];
                snprintf(key, sizeof key, "ms%d", i + 1);
                const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(s_namen, key));
                if (fm_tresor_ms_klartext(i + 1, name ? name : ms[i].name, ms[i].user, ms[i].pass, klar, 1024) == 0)
                    einreihen(seed, enc, key, klar);
            }
        }
    }
    int geaendert = s_korb.n != vorher;
    for (int i = 0; !geaendert && i < s_korb.n; i++) if (strcmp(alt_hash[i], s_korb.e[i].hash)) geaendert = 1;
    if (geaendert) korb_speichern();
    FREIGEBEN();
    sodium_memzero(seed, sizeof seed);
    sodium_memzero(pw, sizeof pw);
    if (klar) { sodium_memzero(klar, 1024); free(klar); }
    if (ms) { sodium_memzero(ms, FM_MS_MAX * sizeof *ms); free(ms); }
}

/* wie fm_sync.pl: vault_resend */
int fm_tresor_job_resend(const cJSON *job, char *r, size_t cap)
{
    const cJSON *p = cJSON_GetObjectItemCaseSensitive(job, "payload");
    const cJSON *nx = cJSON_GetObjectItemCaseSensitive(p, "neu");
    int neu = cJSON_IsTrue(nx) || (cJSON_IsNumber(nx) && nx->valuedouble != 0);
    SPERREN();
    if (!s_optin) {
        FREIGEBEN();
        fm_jobs_meldung(r, cap, fm_m("job_tresor_aus", 0));
        return 0;
    }
    if (neu) {
        pin_loeschen();
        fm_tresor_leeren(&s_korb);
    } else {
        fm_tresor_merker_verwerfen(&s_korb);
    }
    korb_speichern();
    FREIGEBEN();
    fm_jobs_meldung(r, cap, fm_m(neu ? "job_tresor_neu" : "job_tresor_erneut", 0));
    return 1;
}

void fm_tresor_status(cJSON *o)
{
    int fw = fw_gesetzt();
    SPERREN();
    cJSON *t = cJSON_AddObjectToObject(o, "tresor");
    cJSON_AddNumberToObject(t, "optin", s_optin);
    if (s_optin && s_optin_at) cJSON_AddNumberToObject(t, "optin_at", (double)s_optin_at);
    cJSON_AddStringToObject(t, "pin", s_pin_defekt ? "defekt" : s_pin_abgelehnt ? "abgelehnt" : s_pin.belegt ? "ok" : "keiner");
    cJSON_AddNumberToObject(t, "korb", s_korb.n);
    cJSON_AddNumberToObject(t, "widerruf", s_korb.widerruf);
    cJSON_AddNumberToObject(t, "fw_pw", fw);
    FREIGEBEN();
}

/* ---- Einrichtungsseite --------------------------------------------------- */

int fm_tresor_zustimmen(int haken, int textversion)
{
    if (haken != 1 || textversion != FM_TRESOR_TEXTVERSION) return -1;
    long long jetzt = (long long)time(NULL);
    char b[64];
    snprintf(b, sizeof b, "{\"tv\":%d,\"at\":%lld}", FM_TRESOR_TEXTVERSION, jetzt);
    if (fm_nvs_set_blob("t_optin", b, strlen(b)) != 0) return -2;
    SPERREN();
    s_optin = 1;
    s_optin_at = jetzt;
    FREIGEBEN();
    return 0;
}

/* Erst den offenen Widerruf schreiben, dann die Zustimmung loeschen: ein
 * Neustart dazwischen laesst hoechstens Zustimmung UND offenen Widerruf
 * zurueck (der Server loescht, die Eintraege kommen erneut), nie eine
 * geloeschte Zustimmung ohne Widerruf - dann blieben die Eintraege fuer immer
 * auf dem Server (Review P4a, I2). */
int fm_tresor_widerruf(void)
{
    SPERREN();
    fm_tresor_widerrufen(&s_korb);
    int rc = korb_speichern();
    if (rc == 0) {
        fm_nvs_erase_key("t_optin");
        s_optin = 0;
        s_optin_at = 0;
    }
    FREIGEBEN();
    return rc == 0 ? 0 : -1;
}

int fm_tresor_pin_zuruecksetzen(void)
{
    SPERREN();
    pin_loeschen();
    fm_tresor_leeren(&s_korb);
    korb_speichern();
    s_gemeldet_abgelehnt = s_gemeldet_defekt = 0;
    FREIGEBEN();
    return 0;
}

/* ---- Fernwartungs-Passwort: K in einem eigenen Task (rund 35 s) ---------- */

typedef struct { char pw[PW_MAX + 1]; char site[100]; } ableitung_t;

static void fortschritt(void *ctx, uint32_t runde)
{
    (void)ctx;
    s_prozent = (int)((uint64_t)runde * 100 / RUNDEN);
    vTaskDelay(1);   /* der Leerlauf-Task des Kerns muss laufen (Task-Watchdog) */
}

static void ableitung_task(void *arg)
{
    ableitung_t *a = arg;
    uint8_t k[32];
    int64_t t0 = (int64_t)time(NULL);
    fm_tresor_pbkdf2(a->pw, a->site, RUNDEN, k, fortschritt, NULL);
    /* K und Passwort in EINEM Eintrag: ein Neustart beim Schreiben laesst nie
     * ein Passwort mit fremdem K zurueck (Review-Fokus 4) */
    uint8_t b[32 + PW_MAX];
    size_t l = strlen(a->pw);
    memcpy(b, k, 32);
    memcpy(b + 32, a->pw, l);
    int ok = fm_nvs_set_blob("t_fw", b, 32 + l) == 0;
    sodium_memzero(b, sizeof b);
    sodium_memzero(k, sizeof k);
    sodium_memzero(a, sizeof *a);
    free(a);
    ESP_LOGI(TAG, "Fernwartungs-Passwort %s (%lld s)", ok ? "gesetzt" : "nicht gespeichert", (long long)(time(NULL) - t0));
    if (ok) fm_rpc_passwort_geaendert();
    s_fehler = !ok;
    s_fertig = ok;
    s_prozent = 100;
    s_laeuft = 0;
    vTaskDelete(NULL);
}

int fm_tresor_passwort_starten(const char *pw)
{
    size_t l = pw ? strlen(pw) : 0;
    if (l < PW_MIN || l > PW_MAX || !fm_tresor_utf8_gueltig(pw)) return -1;
    if (s_laeuft) return -2;
    fm_kopplung_t k;
    if (fm_kopplung_laden(&k) != 0) return -3;
    ableitung_t *a = calloc(1, sizeof *a);
    if (!a) { sodium_memzero(&k, sizeof k); return -4; }
    strcpy(a->pw, pw);
    snprintf(a->site, sizeof a->site, "%s", k.site);
    sodium_memzero(&k, sizeof k);
    s_laeuft = 1;
    s_fertig = s_fehler = s_prozent = 0;
    if (xTaskCreate(ableitung_task, "fm_ableitung", 6144, a, 1, NULL) != pdPASS) {
        sodium_memzero(a, sizeof *a);
        free(a);
        s_laeuft = 0;
        return -4;   /* Speicher, nicht "laeuft" (Review M7) */
    }
    return 0;
}

/* Neue Kopplung (anderer Standort, womoeglich anderer Partner): Zustimmung,
 * Pin, Korb und Namen gelten nicht mehr; K ist mit der alten SiteId als Salt
 * abgeleitet und wird aus dem gespeicherten Passwort neu abgeleitet
 * (Review M6). */
void fm_tresor_neu_gekoppelt(void)
{
    fm_nvs_erase_key("t_optin");
    fm_nvs_erase_key("t_pin");
    fm_nvs_erase_key("t_korb");
    fm_nvs_erase_key("t_namen");
    SPERREN();
    s_optin = 0;
    s_optin_at = 0;
    memset(&s_pin, 0, sizeof s_pin);
    s_pin_defekt = s_pin_abgelehnt = 0;
    fm_tresor_korb_frei(&s_korb);
    cJSON_Delete(s_namen);
    s_namen = NULL;
    free(s_korb_alt); free(s_pin_alt); free(s_namen_alt);
    s_korb_alt = s_pin_alt = s_namen_alt = NULL;
    s_gemeldet_abgelehnt = s_gemeldet_defekt = 0;
    FREIGEBEN();
    char pw[PW_MAX + 1];
    if (fw_lesen(NULL, pw) == 0) {
        int rc = fm_tresor_passwort_starten(pw);
        ESP_LOGI(TAG, "Neue Kopplung: Schluessel des Fernwartungs-Passworts wird neu abgeleitet (%d)", rc);
    }
    sodium_memzero(pw, sizeof pw);
}

void fm_tresor_passwort_stand(cJSON *o)
{
    cJSON_AddBoolToObject(o, "laeuft", s_laeuft);
    cJSON_AddNumberToObject(o, "prozent", s_prozent);
    cJSON_AddBoolToObject(o, "fertig", s_fertig);
    cJSON_AddBoolToObject(o, "fehler", s_fehler);
    cJSON_AddBoolToObject(o, "gesetzt", fw_gesetzt());
}

int fm_tresor_backup_siegel(fm_sfx1_t *sfx, char *out, size_t cap, long long *version)
{
    if (!s_siegel_server) return 0;
    SPERREN();
    uint8_t enc[32];
    int bereit = !s_pin_defekt && !s_pin_abgelehnt && s_pin.belegt && fm_tresor_pin_enc(&s_pin, enc) == 0;
    long long v = s_pin.version;
    FREIGEBEN();
    if (!bereit) return -1;
    if (fm_sfx1_siegel(sfx, &MITTEL, enc, out, cap)) return -2;
    *version = v;
    return 1;
}
