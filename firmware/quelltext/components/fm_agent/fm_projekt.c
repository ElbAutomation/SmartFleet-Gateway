/* Projektdatei im Datenstrom (Spec 2026-10-08-esp32-p3a-projektdatei, 3): je
 * Miniserver fslist /prog -> neueste Programmdatei -> einmal in den PSRAM ->
 * Durchgang 1 (sha256, Groesse, Kopfangaben) -> projekt/init wie das Plugin
 * (FM::Projekt::Upload) -> bei Bedarf Durchgang 2 mit Upload in Stuecken.
 * Der Server bleibt unveraendert (Spec 2). Laeuft im Backup-Task, nie neben
 * einem Backup (fm_bkplan). */
#include "fm_projekt.h"
#include "fm_backup.h"
#include "fm_agent.h"
#include "fm_http.h"
#include "fm_b64.h"
#include "fm_bkcat.h"
#include "fm_bkplan.h"
#include "fm_loxplan.h"
#include "fm_projektstrom.h"
#include "fm_stueck.h"
#include "fm_inflate_mittel.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WIEDER      3600                /* nach einem Fehlschlag, wie IDENT_RETRY in fm_collect */
#define LOXAPP3_MAX (3 * 1024 * 1024)   /* wie der Inventarabruf */
#define STUECK_STD  (1024 * 1024)       /* = Projekt::CHUNK, wenn der Server keines nennt */
/* PSRAM, der neben der gepackten Datei frei bleiben muss: Stueck und
 * Base64-Rumpf fuer Durchgang 2 plus 1 MB fuer Entpacker, init-Rumpf und
 * Verbindung - sonst passte die Datei, und der Lauf scheiterte erst spaeter
 * (Abschlusspruefung P3a, I2) */
#define RESERVE     (STUECK_STD + STUECK_STD / 3 * 4 + 256 + 1024 * 1024)
/* groesste Einzelbelegung der Reserve: der Base64-Rumpf (h.jcap) */
#define GROESSTER_TEIL (STUECK_STD / 3 * 4 + 256)

static const char *TAG = "fm_projekt";

enum { ERFOLG, FEHLSCHLAG, SOFORT };

typedef struct {
    char ok_version[40];   /* LoxAPPversion3 des letzten erfolgreichen Laufs */
    long long wieder_ab;   /* nach einem Fehlschlag: frueheste neue Pruefung */
    int erzwingen;         /* Auftrag projekt_neu: ohne Schnellpfad */
    int sofort;            /* Laeufe in Folge mit Ergebnis SOFORT */
    char datei[192];       /* Schnellpfad: Programmdatei des letzten Laufs ... */
    long long datei_groesse;
    char sha[65];          /* ... und was sie entpackt ergab (Spec 3.7) */
    long long groesse;
    fm_lp_meta_t meta;
} stand_t;

static stand_t *s_st;      /* FM_MS_MAX Eintraege im PSRAM, beim ersten Gebrauch */
static portMUX_TYPE s_sperre = portMUX_INITIALIZER_UNLOCKED;
static char s_letzt[190];

static stand_t *stand(int msno)
{
    if (msno < 1 || msno > FM_MS_MAX) return NULL;
    if (!s_st) {
        stand_t *s = heap_caps_calloc(FM_MS_MAX, sizeof *s, MALLOC_CAP_SPIRAM);
        if (!s) return NULL;
        taskENTER_CRITICAL(&s_sperre);
        if (!s_st) { s_st = s; s = NULL; }
        taskEXIT_CRITICAL(&s_sperre);
        heap_caps_free(s);
    }
    return &s_st[msno - 1];
}

/* Meldung wie das Plugin: Quelle projekt, msno 0, "Miniserver <n>: ..." mit
 * Code (fm_meldung.h), uebernimmt m. s_letzt liest der Sync-Task - nur unter
 * der Sperre kopieren */
static void melden(const char *sev, int msno, cJSON *m)
{
    cJSON *v = fm_m("ms", 2, fm_mz(msno), m);
    char t[190];
    fm_m_text(v, t, sizeof t);
    fm_agent_meldung(sev, "projekt", 0, v);
    taskENTER_CRITICAL(&s_sperre);
    memcpy(s_letzt, t, sizeof s_letzt);
    taskEXIT_CRITICAL(&s_sperre);
    ESP_LOGI(TAG, "%s", t);
}

void fm_projekt_version(int msno, const char *app_version)
{
    stand_t *s = stand(msno);
    if (!s || !app_version || !app_version[0]) return;
    long long now = (long long)time(NULL);
    taskENTER_CRITICAL(&s_sperre);
    int los = strcmp(s->ok_version, app_version) && now >= s->wieder_ab;
    taskEXIT_CRITICAL(&s_sperre);
    /* Kein eigener Merker "angefordert": fm_bkplan nimmt einen wartenden oder
     * laufenden Miniserver nicht doppelt auf (SCHON). Ein Merker blieb haengen,
     * wenn die Version waehrend eines laufenden Laufs gelesen wurde oder der
     * Miniserver vor dem Lauf entfernt wurde (Abschlusspruefung P3a, I1). */
    if (los) fm_backup_projekt(msno);
}

int fm_projekt_auftrag(int msno, char *r, size_t cap)
{
    for (int n = 1; n <= FM_MS_MAX; n++) {
        if (msno > 0 && n != msno) continue;
        stand_t *s = stand(n);
        if (!s) continue;
        taskENTER_CRITICAL(&s_sperre);
        s->erzwingen = 1;
        taskEXIT_CRITICAL(&s_sperre);
    }
    /* erneut: auch waehrend einer laufenden Pruefung desselben Miniservers
     * eingereiht, sonst laege erzwingen bis zum naechsten Ausloeser herum */
    if (fm_backup_projekt_erneut(msno > 0 ? msno : 0) == FM_BKPLAN_NICHTS) {
        fm_jobs_meldung(r, cap, fm_m("job_ms_nicht_eingerichtet", 0));
        return 0;
    }
    fm_jobs_meldung(r, cap, fm_m("job_projekt_neu", 0));
    return 1;
}

void fm_projekt_status(cJSON *o)
{
    char l[sizeof s_letzt];
    taskENTER_CRITICAL(&s_sperre);
    memcpy(l, s_letzt, sizeof l);
    taskEXIT_CRITICAL(&s_sperre);
    cJSON *p = cJSON_AddObjectToObject(o, "projekt");
    cJSON_AddStringToObject(p, "letzte", l);
}

/* ---- Miniserver ---------------------------------------------------------- */

typedef struct { fm_bk_zeile_t *e; size_t n, cap; int fehler; fm_bk_zerleger_t z; } prog_t;

/* nur Kandidaten behalten: /prog kann beliebig viele andere Dateien enthalten */
static void prog_zeile(void *ctx, const char *zeile, int ueberlang)
{
    prog_t *l = ctx;
    fm_bk_zeile_t z;
    if (ueberlang || l->fehler || fm_bk_zeile(zeile, &z) != 1 || !fm_lp_kandidat(z.name, z.verz)) return;
    if (l->n == l->cap) {
        size_t c = l->cap ? l->cap * 2 : 32;
        fm_bk_zeile_t *neu = heap_caps_realloc(l->e, c * sizeof *neu, MALLOC_CAP_SPIRAM);
        if (!neu) { l->fehler = 1; return; }
        l->e = neu;
        l->cap = c;
    }
    l->e[l->n++] = z;
}

static int prog_strom(void *arg, const uint8_t *p, size_t n)
{
    prog_t *l = arg;
    fm_bk_zerlegen(&l->z, (const char *)p, n, prog_zeile, l);
    return l->fehler ? -1 : 0;
}

typedef struct { uint8_t *p; size_t n, cap; } puffer_t;

static int in_puffer(void *arg, const uint8_t *d, size_t n)
{
    puffer_t *b = arg;
    if (b->n + n > b->cap) return -1;   /* mehr als fslist meldete */
    memcpy(b->p + b->n, d, n);
    b->n += n;
    return 0;
}

/* gepackte Datei einmal in den PSRAM (Spec 3.4); meldet selbst */
static int holen(int msno, fm_http_sitzung_t *s, const fm_bk_zeile_t *d, puffer_t *b)
{
    if (d->groesse <= 0) { melden("error", msno, fm_m("fw_prog_leer", 0)); return -1; }
    /* Die Datei braucht EINEN Block, die Reserve verteilt sich auf getrennte
     * Belegungen (Stueck, Base64-Rumpf, Entpacker, Verbindung): insgesamt
     * frei sein muss sie, als Block nur ihr groesster Teil, der Base64-Rumpf.
     * Bis 1.1.2 verlangte die Pruefung Datei + Reserve in einem Block und
     * lehnte am 28.10. elf Stunden lang ab, obwohl 7,7 MB frei waren - der
     * PSRAM war in zwei Haelften von je 3,8 MB geteilt (testapp-Verlauf). */
    unsigned long long g = (unsigned long long)d->groesse;
    size_t block = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    size_t frei = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    if (g > block) {
        melden("error", msno, fm_m("fw_prog_kein_platz", 2, fm_mz((double)(g / 1024)), fm_mz((double)(block / 1024))));
        return -1;
    }
    if (g + RESERVE > frei) {
        melden("error", msno, fm_m("fw_prog_wenig_speicher", 2, fm_mz((double)((g + RESERVE) / 1024)), fm_mz((double)(frei / 1024))));
        return -1;
    }
    if (!(b->p = heap_caps_malloc((size_t)g, MALLOC_CAP_SPIRAM))) {
        melden("error", msno, fm_m("fw_prog_kein_platz", 2, fm_mz((double)(g / 1024)), fm_mz((double)(block / 1024))));
        return -1;
    }
    block = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    if (block < GROESSTER_TEIL) {
        heap_caps_free(b->p);
        b->p = NULL;
        melden("error", msno, fm_m("fw_prog_kein_platz", 2, fm_mz((double)(GROESSTER_TEIL / 1024)), fm_mz((double)(block / 1024))));
        return -1;
    }
    b->cap = (size_t)d->groesse;
    b->n = 0;
    char url[16 + 3 * sizeof d->name];
    memcpy(url, "/dev/fsget/prog/", 16);
    if (fm_bk_url(d->name, url + 16, sizeof url - 16)) { melden("error", msno, fm_m("fw_prog_name_lang", 0)); return -1; }
    fm_http_antwort_t a;
    esp_task_wdt_reset();
    int ok = fm_http_sitzung_strom(s, url, in_puffer, b, &a) == 0 && a.status == 200 && b->n == b->cap;
    if (!ok) {
        melden("error", msno, fm_m("fw_prog_nicht_holbar", 3, fm_mz(a.status), fm_mz((double)b->n), fm_mz((double)b->cap)));
        return -1;
    }
    return 0;
}

/* ein Durchgang aus dem Puffer; grund bei Fehler */
static void wachhund(void *ctx)
{
    (void)ctx;
    esp_task_wdt_reset();
}

static int entpacken(int ist_zip, const puffer_t *d, fm_senke_fn senke, void *ctx, long long verwerfen,
                     char sha[65], long long *groesse, fm_lp_meta_t *meta, cJSON **grund)
{
    fm_ps_t *p = fm_ps_neu(ist_zip, &FM_INFLATE_ROM, senke, ctx, verwerfen);
    if (p) fm_ps_fortschritt(p, wachhund, NULL);   /* aus 32 KB Eingabe koennen viele MB werden */
    if (!p) {
        *grund = fm_m("fw_entpacken_speicher", 1, fm_mz((double)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024)));
        return -1;
    }
    int rc = 0;
    for (size_t o = 0; rc == 0 && o < d->n; o += 32768) {
        esp_task_wdt_reset();
        rc = fm_ps_schreiben(p, d->p + o, d->n - o < 32768 ? d->n - o : 32768);
    }
    if (rc == 0) rc = fm_ps_ende(p, sha, groesse);
    if (rc) *grund = fm_mt(fm_ps_fehler(p));   /* Diagnose des Entpackers, technisch */
    else if (meta) { size_t kn; const char *k = fm_ps_kopf(p, &kn); fm_lp_metadaten(k, kn, meta); }
    fm_ps_frei(p);
    return rc;
}

/* ---- Server ------------------------------------------------------------------ */

/* LoxAPP3.json direkt an den fertigen init-Rumpf haengen: ohne Kopie in cJSON
 * und ohne Wachsen beim Drucken liegt die Spitze bei Rumpf + 2,3 x LoxAPP3
 * statt rund 3,7 x (Abschlusspruefung P3a, I2). Fehlt sie, ist sie gekappt
 * oder reicht der Speicher nicht, geht init ohne sie - wie beim Plugin, wenn
 * sie nicht holbar ist. kern ist ein JSON-Objekt (endet mit '}'). */
static char *mit_loxapp3(fm_http_sitzung_t *s, char *kern)
{
    static const char FELD[] = ",\"loxapp3\":\"";
    fm_http_antwort_t a;
    if (fm_http_sitzung_get(s, "/data/LoxAPP3.json", LOXAPP3_MAX, &a) != 0 || a.status != 200 || !a.len || a.abgeschnitten) {
        fm_http_frei(&a);
        return kern;
    }
    size_t kl = strlen(kern), bcap = a.len / 3 * 4 + 8;
    char *b = heap_caps_malloc(kl + sizeof FELD + bcap + 4, MALLOC_CAP_SPIRAM);
    if (!b) { fm_http_frei(&a); return kern; }
    size_t o = kl - 1;
    memcpy(b, kern, o);
    memcpy(b + o, FELD, sizeof FELD - 1);
    o += sizeof FELD - 1;
    int l = fm_b64_encode((const uint8_t *)a.body, a.len, b + o, bcap);
    fm_http_frei(&a);
    if (l < 0) { heap_caps_free(b); return kern; }
    memcpy(b + o + (size_t)l, "\"}", 3);
    cJSON_free(kern);
    return b;
}

/* versuche: wie viele Anlaeufe der letzte erfolgreiche Aufruf brauchte - bei
 * complete erkennt das eine verlorene Antwort (wie fm_backup.c) */
static int post(fm_agent_sitzung_t *srv, const char *pfad, const char *body, size_t len, int *st, cJSON **a, int *versuche)
{
    for (int v = 0; v < 4; v++) {
        if (v) vTaskDelay(pdMS_TO_TICKS(2000 << v));   /* 4, 8, 16 s */
        esp_task_wdt_reset();
        if (versuche) *versuche = v + 1;
        /* ein 1,33-MB-Rumpf geht ohne Ereignis hinaus, das den Watchdog bedient (wie fm_backup.c) */
        esp_task_wdt_delete(NULL);
        int rc = fm_agent_sitzung_post(srv, pfad, body, len, st, a);
        esp_task_wdt_add(NULL);
        if (rc == 0) return 0;
    }
    return -1;
}

typedef struct {
    fm_agent_sitzung_t *srv;
    char upload[40];
    size_t jcap;
    char *json;
    int voll, fehler;
    cJSON *grund;         /* Meldung (fm_meldung.h) */
} hoch_t;

/* ein Stueck an projekt/chunk; 409 mit next an fm_stueck, das dort weitermacht */
static int stueck_senden(void *ctx, int nr, const uint8_t *p, size_t n, long long *next)
{
    hoch_t *h = ctx;
    int o = snprintf(h->json, 128, "{\"upload\":\"%s\",\"n\":%d,\"data\":\"", h->upload, nr);
    int l = fm_b64_encode(p, n, h->json + o, h->jcap - (size_t)o - 8);
    if (l < 0) {
        h->fehler = 1;
        cJSON_Delete(h->grund);
        h->grund = fm_m("projekt_uebertragung", 1, fm_m("fw_stueck_zu_gross", 0));
        return -1;
    }
    o += l;
    o += snprintf(h->json + o, 8, "\"}");
    int st = 0;
    cJSON *a = NULL;
    int rc = post(h->srv, "/api/projekt/chunk.php", h->json, (size_t)o, &st, &a, NULL);
    if (rc == 0 && st == 507) { cJSON_Delete(a); h->voll = 1; return -1; }
    double nx = cJSON_GetNumberValue(cJSON_GetObjectItem(a, "next"));
    cJSON_Delete(a);
    if (rc == 0 && st == 200) return 0;
    if (rc == 0 && st == 409 && nx >= 0) { *next = (long long)nx; return 1; }
    h->fehler = 1;
    cJSON_Delete(h->grund);
    h->grund = fm_m("projekt_uebertragung", 1, fm_m("fw_stueck_http", 2, fm_mz(nr), fm_mz(st)));
    return -1;
}

/* st->meta liest und schreibt nur der Backup-Task - ohne Sperre */
static void merken(stand_t *st, const char *appv, const fm_bk_zeile_t *d, const char *sha, long long groesse, const fm_lp_meta_t *meta)
{
    char v[sizeof st->ok_version], n[sizeof st->datei], h[sizeof st->sha];
    snprintf(v, sizeof v, "%s", appv);
    snprintf(n, sizeof n, "%s", d->name);
    snprintf(h, sizeof h, "%s", sha);
    if (meta != &st->meta) st->meta = *meta;
    taskENTER_CRITICAL(&s_sperre);
    memcpy(st->ok_version, v, sizeof v);
    memcpy(st->datei, n, sizeof n);
    st->datei_groesse = d->groesse;
    memcpy(st->sha, h, sizeof h);
    st->groesse = groesse;
    taskEXIT_CRITICAL(&s_sperre);
}

/* ---- Ablauf ------------------------------------------------------------------- */

static int lauf(int msno, const fm_ms_t *ms, stand_t *st, int erzw)
{
    int erg = FEHLSCHLAG, stc = 0, schnell = 0, ist_zip = 0, w;
    char basis[64], g[170], appv[40] = "", sha[65] = "", sha2[65];
    long long groesse = 0, g2 = 0;
    prog_t l = { 0 };
    puffer_t datei = { 0 };
    fm_bk_zeile_t d;
    fm_http_antwort_t a;
    fm_agent_sitzung_t *srv = NULL;
    char *body = NULL;
    cJSON *ant = NULL;
    hoch_t h = { 0 };
    cJSON *gr2 = NULL;
    fm_stueck_t stk = { 0 };
    uint8_t *spuf = NULL;
    fm_ms_basis(ms, basis, sizeof basis);
    fm_http_sitzung_t *s = fm_http_sitzung_neu(basis, ms->user, ms->pass);
    fm_lp_meta_t *meta = heap_caps_calloc(1, sizeof *meta, MALLOC_CAP_SPIRAM);
    if (!s) { melden("error", msno, fm_m("fw_wenig_speicher", 1, fm_m("fw_fuer_verbindung", 0))); goto ende; }
    if (!meta) { melden("error", msno, fm_m("fw_wenig_speicher", 1, fm_m("fw_fuer_kopfangaben", 0))); goto ende; }

    /* Programmversion: quelle_ts beim Server, wie LoxAPPversion3 beim Plugin */
    if (fm_http_sitzung_get(s, "/jdev/sps/LoxAPPversion3", 4096, &a) == 0 && a.status == 200) fm_bk_ll_wert(a.body, appv, sizeof appv);
    fm_http_frei(&a);
    if (!appv[0]) { melden("warn", msno, fm_m("fw_prog_version", 0)); goto ende; }

    /* 1. neueste Programmdatei */
    esp_task_wdt_reset();
    if (fm_http_sitzung_strom(s, "/dev/fslist/prog", prog_strom, &l, &a) != 0 || a.status != 200 || l.fehler) {
        melden("warn", msno, fm_m("projekt_verzeichnis", 0));
        goto ende;
    }
    fm_bk_zerlegen_ende(&l.z, prog_zeile, &l);
    w = fm_lp_waehle(l.e, l.n);
    if (w < 0) { melden("warn", msno, fm_m("projekt_kein_stand", 0)); goto ende; }
    d = l.e[w];
    ist_zip = fm_ps_art(d.name);

    /* 2./3. Schnellpfad oder Durchgang 1 */
    taskENTER_CRITICAL(&s_sperre);
    schnell = !erzw && st->sha[0] && !strcmp(st->datei, d.name) && st->datei_groesse == d.groesse;
    if (schnell) { memcpy(sha, st->sha, sizeof sha); groesse = st->groesse; }
    taskEXIT_CRITICAL(&s_sperre);
    if (schnell) *meta = st->meta;   /* Kopfangaben des letzten Laufs (Spec 3.7) */
    if (!schnell) {
        if (holen(msno, s, &d, &datei)) goto ende;
        cJSON *gr = NULL;
        if (entpacken(ist_zip, &datei, NULL, NULL, 0, sha, &groesse, meta, &gr)) {
            melden("error", msno, fm_m("fw_prog_nicht_lesbar", 1, gr));
            goto ende;
        }
    }

    /* 4. init wie FM::Projekt::Upload, LoxAPP3.json mit */
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "msno", msno);
    cJSON_AddStringToObject(j, "quelle_ts", appv);
    cJSON_AddStringToObject(j, "sha256", sha);
    cJSON_AddNumberToObject(j, "size", (double)groesse);
    if (meta->config_version[0]) cJSON_AddStringToObject(j, "config_version", meta->config_version);
    if (meta->creator[0]) cJSON_AddStringToObject(j, "creator", meta->creator);
    if (meta->cust[0]) cJSON_AddStringToObject(j, "cust", meta->cust);
    if (meta->config_ts > 0) cJSON_AddNumberToObject(j, "config_ts", (double)meta->config_ts);
    body = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (body) body = mit_loxapp3(s, body);
    srv = fm_agent_sitzung_neu();
    if (!body || !srv) { melden("error", msno, fm_m("fw_nicht_gekoppelt", 0)); goto ende; }
    if (post(srv, "/api/projekt/init.php", body, strlen(body), &stc, &ant, NULL)) {
        melden("error", msno, fm_m("projekt_uebertragung", 1, fm_m("fw_server_nicht_erreichbar", 0)));
        goto ende;
    }
    cJSON_free(body);
    body = NULL;
    const char *err = cJSON_GetStringValue(cJSON_GetObjectItem(ant, "error"));
    if (stc == 409 && err && !strcmp(err, "ms_konflikt")) {
        /* wie das Plugin: erst eine neue Programmversion loest wieder einen Versuch aus */
        melden("warn", msno, fm_m("nicht_hochgeladen_grund", 1, fm_m("grund_anderes_gateway", 0)));
        merken(st, appv, &d, sha, groesse, meta);
        erg = ERFOLG;
        goto ende;
    }
    if (stc == 507) { melden("warn", msno, fm_m("nicht_hochgeladen_grund", 1, fm_m("grund_speicher_voll", 0))); goto ende; }
    if (stc != 200) {
        snprintf(g, sizeof g, "init: HTTP %d", stc);
        melden("error", msno, fm_m("projekt_uebertragung", 1, fm_mt(g)));
        goto ende;
    }
    if (cJSON_GetNumberValue(cJSON_GetObjectItem(ant, "known")) == 1) {
        ESP_LOGI(TAG, "Miniserver %d: Projektdatei unveraendert, der Server kennt sie", msno);
        merken(st, appv, &d, sha, groesse, meta);
        erg = ERFOLG;
        goto ende;
    }
    if (schnell) {
        /* der Server kennt den gemerkten Stand nicht mehr: naechster Lauf mit echter Datei (Plugin: retry) */
        ESP_LOGI(TAG, "Miniserver %d: Server kennt den gemerkten Stand nicht - voller Weg", msno);
        taskENTER_CRITICAL(&s_sperre);
        st->sha[0] = 0;
        taskEXIT_CRITICAL(&s_sperre);
        erg = SOFORT;
        goto ende;
    }

    /* 6. Durchgang 2 mit Upload */
    const char *u = cJSON_GetStringValue(cJSON_GetObjectItem(ant, "upload"));
    double nx = cJSON_GetNumberValue(cJSON_GetObjectItem(ant, "next"));
    double ch = cJSON_GetNumberValue(cJSON_GetObjectItem(ant, "chunk"));
    h.srv = srv;
    snprintf(h.upload, sizeof h.upload, "%s", u ? u : "");
    int start = nx >= 0 ? (int)nx : 0;   /* NaN (fehlt) vergleicht falsch -> 0 */
    size_t stueck = ch >= 65536 && ch <= 4 * 1024 * 1024 ? (size_t)ch : STUECK_STD;
    h.jcap = stueck / 3 * 4 + 256;
    spuf = heap_caps_malloc(stueck, MALLOC_CAP_SPIRAM);
    h.json = heap_caps_malloc(h.jcap, MALLOC_CAP_SPIRAM);
    if (!h.upload[0] || !spuf || !h.json) { melden("error", msno, fm_m("fw_wenig_speicher", 1, fm_m("fw_fuer_upload", 0))); goto ende; }
    fm_stueck_init(&stk, spuf, stueck, start, stueck_senden, &h);
    int rc = entpacken(ist_zip, &datei, fm_stueck_daten, &stk, (long long)start * (long long)stueck, sha2, &g2, NULL, &gr2);
    if (rc == 0) rc = fm_stueck_ende(&stk);
    if (h.voll) { melden("warn", msno, fm_m("nicht_hochgeladen_grund", 1, fm_m("grund_speicher_voll", 0))); goto ende; }
    if (h.fehler) {
        melden("error", msno, h.grund ? h.grund : fm_m("projekt_uebertragung", 1, fm_m("fw_fehler", 0)));
        h.grund = NULL;
        goto ende;
    }
    if (rc && stk.fehler) {
        /* 409 mit next hinter dem gesendeten Stueck oder ueber das Dateiende */
        melden("error", msno, fm_m("projekt_uebertragung", 1, fm_m("fw_server_andere_stelle", 0)));
        goto ende;
    }
    if (rc) {
        melden("error", msno, fm_m("fw_prog_nicht_lesbar", 1, gr2));
        gr2 = NULL;
        goto ende;
    }
    /* 7. gleiche Datei wie in Durchgang 1? */
    if (strcmp(sha2, sha) || g2 != groesse) {
        melden("warn", msno, fm_m("fw_prog_geaendert", 0));
        erg = SOFORT;
        goto ende;
    }
    char cb[80];
    snprintf(cb, sizeof cb, "{\"upload\":\"%s\"}", h.upload);
    cJSON_Delete(ant);
    ant = NULL;
    int versuche = 0;
    int prc = post(srv, "/api/projekt/complete.php", cb, strlen(cb), &stc, &ant, &versuche);
    if (prc == 0 && stc == 404 && versuche > 1) {
        /* Antwort auf den ersten Versuch verloren, der Server hatte schon
         * abgeschlossen (wie fm_backup.c); die naechste Pruefung klaert es */
        melden("warn", msno, fm_m("fw_abschluss_unklar_projekt", 0));
        erg = SOFORT;
        goto ende;
    }
    if (prc || stc != 200) {
        snprintf(g, sizeof g, "complete: HTTP %d", stc);
        melden("error", msno, fm_m("projekt_uebertragung", 1, fm_mt(g)));
        goto ende;
    }
    merken(st, appv, &d, sha, groesse, meta);
    melden("info", msno, fm_m("projekt_aktualisiert", 0));
    erg = ERFOLG;
ende:
    cJSON_Delete(h.grund);
    cJSON_Delete(gr2);
    cJSON_Delete(ant);
    cJSON_free(body);
    heap_caps_free(spuf);
    heap_caps_free(h.json);
    fm_agent_sitzung_ende(srv);
    heap_caps_free(datei.p);
    heap_caps_free(l.e);
    heap_caps_free(meta);
    fm_http_sitzung_ende(s);
    return erg;
}

void fm_projekt_lauf(int msno, const fm_ms_t *ms)
{
    stand_t *st = stand(msno);
    if (!st) { melden("error", msno, fm_m("fw_wenig_speicher", 1, fm_m("fw_fuer_projektstand", 0))); return; }
    taskENTER_CRITICAL(&s_sperre);
    int erzw = st->erzwingen;
    st->erzwingen = 0;
    taskEXIT_CRITICAL(&s_sperre);
    int erg = lauf(msno, ms, st, erzw);
    /* SOFORT: gleich noch einmal statt erst beim naechsten Sammellauf - aber
     * hoechstens zweimal in Folge, dann wie ein Fehlschlag */
    int nochmal = 0;
    if (erg == SOFORT && ++st->sofort > 2) erg = FEHLSCHLAG;
    if (erg != SOFORT) st->sofort = 0;
    else nochmal = 1;
    taskENTER_CRITICAL(&s_sperre);
    st->wieder_ab = erg == FEHLSCHLAG ? (long long)time(NULL) + WIEDER : 0;
    taskEXIT_CRITICAL(&s_sperre);
    if (nochmal) fm_backup_projekt_erneut(msno);
}
