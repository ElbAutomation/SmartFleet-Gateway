/* Backup im Datenstrom (Spec 2026-10-06-esp32-p2-backup, 3): je Miniserver
 * fslist -> backup/init (stream) -> fsget -> 7z-Writer -> 1-MB-Stuecke ueber
 * eine gehaltene Verbindung -> backup/complete. Kein Wiederaufsetzen, keine
 * lokalen Generationen; verschluesselt mit dem Passwort des Miniservers wie
 * beim Plugin (fm_backup.pl, FM::Miniserver::backup_passwort). */
#include "fm_backup.h"
#include "fm_agent.h"
#include "fm_http.h"
#include "fm_ms.h"
#include "fm_net.h"
#include "fm_7z.h"
#include "fm_7z_mittel.h"
#include "fm_7zkey.h"
#include "fm_b64.h"
#include "fm_bkcat.h"
#include "fm_bkfehl.h"
#include "fm_cron.h"
#include "fm_firewall.h"
#include "fm_bkplan.h"
#include "fm_projekt.h"
#include "fm_sfx1.h"
#include "fm_tresor_geraet.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "mbedtls/sha256.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define STUECK      (1024 * 1024)            /* = Backup::CHUNK des Servers */
#define JSON_PLATZ  (STUECK / 3 * 4 + 256)
#define MAX_TIEFE   8                        /* wie FM::Backup::Fetch::walk */
/* Keine feste Hoechstzahl an Dateien und keine Groessengrenze der fslist:
 * wie ein Kundenminiserver aussieht, ist nicht bekannt. Die Grenze ist der
 * freie PSRAM - reicht er nicht, scheitert der Lauf mit einer Meldung im
 * Systemstatus (Nutzervorgabe 2026-10-08). */
#define PFAD_MAX    400
#define DATEI_PUFFER (3 * 1024 * 1024)   /* Dateien bis hier erst ganz lesen, dann packen */
#define RESERVE      (1536 * 1024)       /* PSRAM fuer Namen, Listen und Kopf waehrend des Laufs */
#define SFX_SEGMENT  (64 * 1024)          /* Segment im Format SFX1 (Backups mit dem Passwort Tresor) */

static const char *TAG = "fm_backup";
/* Immer nur ein Miniserver im Backup, weitere warten (fm_bkplan). Auftraege
 * kommen aus dem Sync-Task, abgearbeitet wird im Backup-Task - deshalb hinter
 * einer Sperre. */
static fm_bkplan_t s_plan;
static portMUX_TYPE s_plan_sperre = portMUX_INITIALIZER_UNLOCKED;
static long long s_zuletzt = -1;          /* Bezugspunkt fuer den Zeitplan (RAM, wie fm_backup.pl) */
static int s_offset;                      /* Versatz der Ortszeit, vom Miniserver */
static long long s_offset_ts;
static char s_letzt[190];
static int s_fw_rest;                     /* Sekunden, die dieser Lauf noch auf die Firewall wartet */
static size_t s_dp_cap;                   /* Dateipuffer des letzten Laufs (Status) */

typedef struct { char *pfad; long long groesse; char datum[20]; } eintrag_t;
typedef struct { char *pfad; int tiefe; } ordner_t;
typedef struct {
    eintrag_t *e;
    size_t n, cap;
    long long summe;
    int fehler;
    size_t zu_lang;
    ordner_t *o;          /* noch aufzulistende Ordner */
    size_t no, cap_o;
    cJSON *grund;         /* Meldung (fm_meldung.h) */
    fm_bkf_liste_t fehl;  /* nicht gesicherte Dateien mit Grund (Meldung und Detail) */
} liste_t;

typedef struct {
    fm_agent_sitzung_t *srv;
    char upload[40];
    uint8_t *puf;         /* Ausgabe des Writers; waechst nur, solange halten gesetzt ist */
    size_t plen, cap;
    int halten;           /* waehrend eines ungepufferten fsget nicht hochladen */
    int nr;
    char *json;
    long long gesamt;
    mbedtls_sha256_context tail;
    int fehler;
    int voll;             /* Server: Speicherplatz des Standorts erschoepft (507) */
    int versuche;         /* Versuche des letzten POST (complete: verlorene Antwort erkennen) */
    int ganz;             /* versiegelt: Pruefsumme ueber alle Bytes (SFX1), nicht ab Byte 32 */
    cJSON *grund;         /* Meldung (fm_meldung.h) */
} hoch_t;

/* Meldung wie das Plugin: Quelle backup, msno 0, "Miniserver <n>: ..." mit
 * Code (fm_meldung.h). Uebernimmt m; detail (optional) wird kopiert. */
static void melden_d(const char *sev, int msno, cJSON *m, const char *detail)
{
    cJSON *v = fm_m("ms", 2, fm_mz(msno), m);
    char t[190];
    fm_m_text(v, t, sizeof t);
    fm_agent_meldung_d(sev, "backup", 0, v, detail);
    /* s_letzt liest der Sync-Task (fm_backup_status) - nur unter der Sperre */
    taskENTER_CRITICAL(&s_plan_sperre);
    memcpy(s_letzt, t, sizeof s_letzt);
    taskEXIT_CRITICAL(&s_plan_sperre);
    ESP_LOGI(TAG, "%s", t);
}

static void melden(const char *sev, int msno, cJSON *m)
{
    melden_d(sev, msno, m, NULL);
}

/* Grund eines Fehlschlags setzen bzw. an melden() weitergeben */
static void grund_setzen(cJSON **g, cJSON *m) { cJSON_Delete(*g); *g = m; }
static cJSON *grund_nehmen(cJSON **g, cJSON *sonst)
{
    cJSON *m = *g ? *g : sonst;
    if (*g) cJSON_Delete(sonst);
    *g = NULL;
    return m;
}

/* Speichermangel immer mit Stufe und Zahlen in den Systemstatus; wofuer ist
 * ein Code wie fw_fuer_puffer */
static void ohne_speicher(int msno, const char *wofuer, size_t dateien)
{
    melden("error", msno, fm_m("fw_kein_speicher", 4, fm_m(wofuer, 0), fm_mz((double)dateien),
                               fm_mz((double)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024)),
                               fm_mz((double)(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024))));
}

static int an(const cJSON *x) { return cJSON_IsTrue(x) || (cJSON_IsNumber(x) && x->valuedouble != 0); }

/* ---- Upload ------------------------------------------------------------ */

static int post_json(hoch_t *h, const char *pfad, const char *body, size_t len, int *st, cJSON **a)
{
    for (int v = 0; v < 4; v++) {
        if (v) vTaskDelay(pdMS_TO_TICKS(2000 << v));   /* 4, 8, 16 s */
        esp_task_wdt_reset();
        h->versuche = v + 1;
        /* Ein 1,33-MB-Rumpf geht in einem Aufruf hinaus, ohne Ereignis, das den
         * Watchdog bedient; bei schwachem WLAN dauert das ueber 60 s. Waehrend
         * des POST deshalb abmelden - das Zeitlimit je Socket-Vorgang (30 s)
         * begrenzt einen Haenger trotzdem (Review P2, Punkt 5). */
        esp_task_wdt_delete(NULL);
        int rc = fm_agent_sitzung_post(h->srv, pfad, body, len, st, a);
        esp_task_wdt_add(NULL);
        if (rc == 0) return 0;
    }
    return -1;
}

/* die ersten n Byte des Puffers als Stueck hochladen und vorn entfernen */
static int stueck_senden(hoch_t *h, size_t n)
{
    if (!n) return 0;
    int o = snprintf(h->json, 128, "{\"upload\":\"%s\",\"n\":%d,\"data\":\"", h->upload, h->nr);
    int l = fm_b64_encode(h->puf, n, h->json + o, JSON_PLATZ - (size_t)o - 8);
    if (l < 0) return -1;
    o += l;
    o += snprintf(h->json + o, 8, "\"}");
    int st = 0;
    cJSON *a = NULL;
    int rc = post_json(h, "/api/backup/chunk.php", h->json, (size_t)o, &st, &a);
    if (rc == 0 && st == 507) {
        /* Speicherplatz des Standorts erschoepft: der Server hat den Upload schon
         * entfernt - keine Wiederholung, kein complete (wie FM::Backup::Strom) */
        cJSON_Delete(a);
        h->voll = 1;
        grund_setzen(&h->grund, fm_m("nicht_hochgeladen_grund", 1, fm_m("grund_speicher_voll_stueck", 1, fm_mz(h->nr))));
        return -1;
    }
    /* Verlorene Antwort: der Server hat das Stueck schon (409, next = nr + 1) */
    int ok = rc == 0 && (st == 200 || (st == 409 && cJSON_GetNumberValue(cJSON_GetObjectItem(a, "next")) == h->nr + 1));
    cJSON_Delete(a);
    if (!ok) {
        grund_setzen(&h->grund, fm_m("grund_uebertragung_stueck", 2, fm_mz(h->nr), fm_mz(st)));
        return -1;
    }
    h->nr++;
    memmove(h->puf, h->puf + n, h->plen - n);
    h->plen -= n;
    return 0;
}

/* alle vollen Stuecke hinaus (nicht waehrend halten) */
static int volle_senden(hoch_t *h)
{
    while (!h->halten && h->plen >= STUECK)
        if (stueck_senden(h, STUECK)) return -1;
    return 0;
}

/* Ausgabe des Writers: sha256_tail ueber alles ab Byte 32. Waehrend eines
 * ungepufferten fsget waechst der Puffer, statt hochzuladen - haengt ein
 * Upload mitten im Lesen, bricht der Miniserver ab (Review P2, Punkt 3). */
static int aus(void *ctx, const uint8_t *p, size_t n)
{
    hoch_t *h = ctx;
    if (h->fehler) return -1;
    long long vor = h->gesamt;
    if (h->ganz) {
        mbedtls_sha256_update(&h->tail, p, n);
    } else if (vor + (long long)n > 32) {
        size_t ab = vor >= 32 ? 0 : (size_t)(32 - vor);
        mbedtls_sha256_update(&h->tail, p + ab, n - ab);
    }
    if (h->plen + n > h->cap) {
        /* nur um den Bedarf wachsen: im PSRAM ist nach einigen tausend Dateien
         * kein Block fuer das Doppelte mehr frei (Volltest P2) */
        size_t c = h->plen + n + 256 * 1024;
        uint8_t *neu = heap_caps_realloc(h->puf, c, MALLOC_CAP_SPIRAM);
        if (!neu) {
            grund_setzen(&h->grund, fm_m("fw_puffer_grosse_datei", 1, fm_mz((double)(h->plen / 1024))));
            h->fehler = 1;
            return -1;
        }
        h->puf = neu;
        h->cap = c;
    }
    memcpy(h->puf + h->plen, p, n);
    h->plen += n;
    h->gesamt += (long long)n;
    if (volle_senden(h)) { h->fehler = 1; return -1; }
    return 0;
}

/* ---- Miniserver --------------------------------------------------------- */

static unsigned psram_frei_kb(void) { return (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024); }

static int liste_voll(liste_t *l)
{
    grund_setzen(&l->grund, fm_m("fw_speicher_dateiliste", 2, fm_mz((double)l->n), fm_mz(psram_frei_kb())));
    return -1;
}

static int liste_add(liste_t *l, const char *pfad, long long g, const char *datum)
{
    if (l->n == l->cap) {
        size_t c = l->cap ? l->cap + l->cap / 2 : 256;   /* +50 %: nach einigen tausend Dateien ist kein Block fuer das Doppelte frei */
        eintrag_t *e = heap_caps_realloc(l->e, c * sizeof *e, MALLOC_CAP_SPIRAM);
        if (!e) return liste_voll(l);
        l->e = e;
        l->cap = c;
    }
    eintrag_t *e = &l->e[l->n];
    e->pfad = heap_caps_malloc(strlen(pfad) + 1, MALLOC_CAP_SPIRAM);
    if (!e->pfad) return liste_voll(l);
    strcpy(e->pfad, pfad);
    e->groesse = g;
    snprintf(e->datum, sizeof e->datum, "%s", datum);
    l->n++;
    l->summe += g;   /* keine feste Hoechstgroesse: die Grenze setzt der Server (Speicherplatz des Standorts) */
    return 0;
}

static int ordner_add(liste_t *l, const char *pfad, int tiefe)
{
    if (l->no == l->cap_o) {
        size_t c = l->cap_o ? l->cap_o * 2 : 16;
        ordner_t *o = heap_caps_realloc(l->o, c * sizeof *o, MALLOC_CAP_SPIRAM);
        if (!o) return liste_voll(l);
        l->o = o;
        l->cap_o = c;
    }
    char *p = heap_caps_malloc(strlen(pfad) + 1, MALLOC_CAP_SPIRAM);
    if (!p) return liste_voll(l);
    strcpy(p, pfad);
    l->o[l->no++] = (ordner_t){ p, tiefe };
    return 0;
}

/* Auflisten im Strom: die fslist eines Ordners wird zeilenweise gelesen (der
 * Ordner /stats hat schnell einige hundert KB Liste), Unterordner kommen auf
 * einen Stapel und werden danach aufgelistet - waehrend eines Abrufs ist die
 * Sitzung belegt. */
typedef struct { liste_t *l; const char *pfad; int tiefe; fm_bk_zerleger_t z; char voll[PFAD_MAX]; } auflisten_t;

static void listenzeile(void *ctx, const char *zeile, int ueberlang)
{
    auflisten_t *a = ctx;
    liste_t *l = a->l;
    if (l->fehler) return;
    fm_bk_zeile_t e;
    int zr = ueberlang ? -1 : fm_bk_zeile(zeile, &e);
    if (zr == 0) return;
    /* zu lange Namen und Pfade: nicht still uebergehen - sie zaehlen als
     * fehlend, der Lauf gilt nicht als vollstaendig */
    if (zr < 0 || snprintf(a->voll, sizeof a->voll, "%s/%s", a->pfad, e.name) >= (int)sizeof a->voll) {
        /* Name unbekannt (Zeile zu lang) oder abgeschnitten: so weit bekannt */
        if (zr < 0) snprintf(a->voll, sizeof a->voll, "%s/\xE2\x80\xA6", a->pfad);
        if (fm_bkf_add(&l->fehl, a->voll, FM_BKF_LANG, 0)) l->fehler = 1;
        l->zu_lang++;
        return;
    }
    if (fm_bk_ausgeschlossen(a->voll)) return;
    if (e.verz) {
        if (a->tiefe + 1 <= MAX_TIEFE && ordner_add(l, a->voll, a->tiefe + 1)) l->fehler = 1;
    } else if (liste_add(l, a->voll, e.groesse, e.datum)) {
        l->fehler = 1;
    }
}

static int listenstrom(void *arg, const uint8_t *p, size_t n)
{
    auflisten_t *a = arg;
    fm_bk_zerlegen(&a->z, (const char *)p, n, listenzeile, a);
    return a->l->fehler ? -1 : 0;
}

/* Abruf im Strom; sperrt die Application Firewall des Miniservers (HTTP 429),
 * die genannte Zeit abwarten und wiederholen. Der Rumpf einer 429 erreicht cb
 * nicht, die Wiederholung beginnt also bei null. Kommt 429 zurueck, reicht das
 * Budget des Laufs nicht: der Aufrufer bricht ab, denn die Sperre gilt fuer
 * jede weitere Anfrage. */
static int ms_strom(fm_http_sitzung_t *s, const char *pfad, int (*cb)(void *, const uint8_t *, size_t), void *arg,
                    fm_http_antwort_t *a)
{
    for (;;) {
        int rc = fm_http_sitzung_strom(s, pfad, cb, arg, a);
        if (a->status != 429) return rc;
        int sek = fm_fw_warten(&s_fw_rest, a->retry_after);
        if (!sek) {
            ESP_LOGW(TAG, "%s: HTTP 429, Application Firewall sperrt noch %d s - Abbruch (uebrig %d s)", pfad,
                     fm_fw_wartezeit(a->retry_after), s_fw_rest);
            return rc;
        }
        ESP_LOGW(TAG, "%s: HTTP 429, Application Firewall sperrt - Wiederholung in %d s", pfad, sek);
        fm_http_sitzung_trennen(s);
        for (int i = 0; i < sek; i++) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_task_wdt_reset();
        }
    }
}

static void auflisten(fm_http_sitzung_t *s, liste_t *l, const char *dirs[], int nd)
{
    for (int i = nd - 1; i >= 0 && !l->fehler; i--) if (ordner_add(l, dirs[i], 0)) l->fehler = 1;
    char *url = heap_caps_malloc(3 * PFAD_MAX + 16, MALLOC_CAP_SPIRAM);
    auflisten_t *a = heap_caps_calloc(1, sizeof *a, MALLOC_CAP_SPIRAM);
    if (!url || !a) { l->fehler = 1; liste_voll(l); }
    while (!l->fehler && l->no) {
        ordner_t o = l->o[--l->no];
        memcpy(url, "/dev/fslist", 11);
        if (fm_bk_url(o.pfad, url + 11, 3 * PFAD_MAX)) {
            if (fm_bkf_add(&l->fehl, o.pfad, FM_BKF_LANG, 0)) l->fehler = 1;
            l->zu_lang++;
        } else {
            *a = (auflisten_t){ .l = l, .pfad = o.pfad, .tiefe = o.tiefe };
            fm_http_antwort_t r;
            esp_task_wdt_reset();
            int ok = ms_strom(s, url, listenstrom, a, &r) == 0 && r.status == 200;
            if (ok && !l->fehler) fm_bk_zerlegen_ende(&a->z, listenzeile, a);
            if (!ok && !l->fehler) {
                /* wie das Plugin (fm_backup.pl): ein nicht lesbarer Ordner bricht ab */
                grund_setzen(&l->grund, r.status == 429 ? fm_m("grund_firewall", 0)
                                                        : fm_m("fw_auflisten_http", 2, fm_mt(o.pfad), fm_mz(r.status)));
                l->fehler = 1;
            }
        }
        heap_caps_free(o.pfad);
    }
    heap_caps_free(url);
    heap_caps_free(a);
}

typedef struct { fm_7z_t *z; long long bytes; } lesen_t;

/* Versiegelt (Spec 2026-10-21-backup-tresor, 4.2): das 7z ab Byte 32 geht in
 * den SFX1-Writer, dessen Ausgabe in aus(); die 32 Byte Platzhalter vorn
 * nicht - der Startkopf kommt verschluesselt mit complete. */
typedef struct { fm_sfx1_t *s; long long n; } zu_sfx_t;

static int an_sfx(void *arg, const uint8_t *p, size_t n)
{
    zu_sfx_t *z = arg;
    size_t ab = z->n >= 32 ? 0 : (size_t)(32 - z->n);
    z->n += (long long)n;
    if (ab >= n) return 0;
    return fm_sfx1_daten(z->s, p + ab, n - ab);
}

static void *psram(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }

static int an_writer(void *arg, const uint8_t *p, size_t n)
{
    lesen_t *r = arg;
    r->bytes += (long long)n;
    return fm_7z_daten(r->z, p, n);
}

/* Datei erst ganz in den PSRAM: haengt das Hochladen eines Stuecks mitten in
 * einem fsget, bricht der Miniserver die Verbindung ab (Durchstich 2026-10-07:
 * 196608 von 494372 Byte, HTTP 0). Hochgeladen wird so nur zwischen Dateien. */
typedef struct { uint8_t *p; size_t n, cap; } dpuf_t;

static int an_puffer(void *arg, const uint8_t *p, size_t n)
{
    dpuf_t *d = arg;
    if (d->n + n > d->cap) return -1;
    memcpy(d->p + d->n, p, n);
    d->n += n;
    return 0;
}

static void liste_frei(liste_t *l)
{
    for (size_t i = 0; i < l->n; i++) heap_caps_free(l->e[i].pfad);
    heap_caps_free(l->e);
    for (size_t i = 0; i < l->no; i++) heap_caps_free(l->o[i].pfad);
    heap_caps_free(l->o);
    cJSON_Delete(l->grund);
    fm_bkf_frei(&l->fehl);
    memset(l, 0, sizeof *l);
}

static void ms_wert(fm_http_sitzung_t *s, const char *pfad, char *out, size_t cap)
{
    fm_http_antwort_t a;
    out[0] = 0;
    if (fm_http_sitzung_get(s, pfad, 2048, &a) == 0 && a.status == 200) fm_bk_ll_wert(a.body, out, cap);
    fm_http_frei(&a);
}

/* Datenstrom eines Miniservers: Dateien lesen, packen, hochladen, abschliessen */
static void strom(int msno, const fm_ms_t *ms, fm_http_sitzung_t *s, liste_t *l, const char *upload, fm_agent_sitzung_t *srv,
                  fm_sfx1_t *sfx)
{
    hoch_t h = { .srv = srv, .ganz = sfx != NULL };
    zu_sfx_t zs = { sfx, 0 };
    dpuf_t dp = { 0 };
    snprintf(h.upload, sizeof h.upload, "%s", upload);
    h.cap = STUECK;
    h.puf = heap_caps_malloc(h.cap, MALLOC_CAP_SPIRAM);
    h.json = heap_caps_malloc(JSON_PLATZ, MALLOC_CAP_SPIRAM);
    fm_bk_datei_t *erf = heap_caps_calloc(l->n, sizeof *erf, MALLOC_CAP_SPIRAM);
    char *url = heap_caps_malloc(3 * PFAD_MAX + 16, MALLOC_CAP_SPIRAM);
    mbedtls_sha256_init(&h.tail);
    mbedtls_sha256_starts(&h.tail, 0);
    fm_7z_mittel_t m;
    fm_7z_mittel_geraet(&m);
    fm_7z_t *z = NULL;
    if (!h.puf || !h.json || !erf || !url) { ohne_speicher(msno, "fw_fuer_puffer", l->n); goto ende; }
    if (sfx) {
        /* Passwort Tresor: 7z ohne AES, SFX1 dahinter; das Miniserver-Passwort
         * dient nur noch der Anmeldung am Miniserver */
        if (fm_sfx1_beginnen(sfx, aus, &h)) { ohne_speicher(msno, "fw_fuer_archiv", l->n); goto ende; }
        z = fm_7z_neu(&m, NULL, 0, an_sfx, &zs);
    } else {
        uint8_t key[32];
        esp_task_wdt_reset();
        if (fm_7zkey(&m, ms->pass, key)) { melden("error", msno, fm_m("fw_ms_passwort_unbrauchbar", 0)); goto ende; }
        esp_task_wdt_reset();
        z = fm_7z_neu(&m, key, 0, aus, &h);
        memset(key, 0, sizeof key);
    }
    if (!z) { ohne_speicher(msno, "fw_fuer_archiv", l->n); goto ende; }

    /* Dateipuffer bis 3 MB, nach dem freien PSRAM bemessen: Listen, Namen im
     * Writer und der Kopf brauchen bei einigen tausend Dateien selbst einige
     * MB (Review P2, Punkt 4). Groessere Dateien laufen ueber "halten". */
    size_t frei = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    dp.cap = frei > DATEI_PUFFER + RESERVE ? DATEI_PUFFER : (frei > RESERVE + 256 * 1024 ? frei - RESERVE : 0);
    if (dp.cap) dp.p = heap_caps_malloc(dp.cap, MALLOC_CAP_SPIRAM);
    if (!dp.p) dp.cap = 0;
    s_dp_cap = dp.cap;
    size_t ne = 0, fehlend = l->zu_lang;
    int abbruch = 0, ohne_verbindung = 0;
    for (size_t i = 0; i < l->n && !abbruch; i++) {
        memcpy(url, "/dev/fsget", 10);
        if (fm_bk_url(l->e[i].pfad, url + 10, 3 * PFAD_MAX)) {
            fm_bkf_add(&l->fehl, l->e[i].pfad, FM_BKF_LANG, 0);
            fehlend++;
            continue;
        }
        fm_http_antwort_t a;
        if (l->e[i].groesse <= (long long)dp.cap) {
            /* gepuffert: Lesefehler (auch mitten in der Datei) kosten nur diese
             * Datei - einmal wiederholt, dann fehlt sie wie beim Plugin */
            int ok = 0;
            for (int v = 0; v < 2 && !ok; v++) {
                dp.n = 0;
                esp_task_wdt_reset();
                ok = ms_strom(s, url, an_puffer, &dp, &a) == 0 && a.status == 200;
                if (a.status == 429) break;
            }
            if (a.status == 429) {
                /* nicht jede weitere Datei einzeln als "nicht gesichert" verbuchen */
                grund_setzen(&h.grund, fm_m("grund_firewall", 0));
                abbruch = 1;
                break;
            }
            if (!ok) {
                fm_bkf_add_http(&l->fehl, l->e[i].pfad, a.status);
                fehlend++;
                ESP_LOGW(TAG, "%s nicht holbar (HTTP %d, %u Byte)", l->e[i].pfad, a.status, (unsigned)dp.n);
                /* Miniserver weg (keine Verbindung): nicht stundenlang jede
                 * Datei einzeln versuchen (Review P2, Punkt 6) */
                if (a.status == 0 && ++ohne_verbindung >= 3) {
                    grund_setzen(&h.grund, fm_m("fw_ms_weg", 1, fm_mt(l->e[i].pfad)));
                    abbruch = 1;
                }
                continue;
            }
            ohne_verbindung = 0;
            if (fm_7z_datei(z, l->e[i].pfad + 1) || fm_7z_daten(z, dp.p, dp.n)) {
                if (!h.fehler)
                    grund_setzen(&h.grund, fm_m("fw_archiv_nicht_schreibbar", 3, fm_mt(l->e[i].pfad), fm_mz((double)ne),
                                                fm_mz(psram_frei_kb())));
                abbruch = 1;
                break;
            }
        } else {
            /* groesser als der Puffer: direkt in den Writer; waehrend des Lesens
             * nicht hochladen (halten), der Stueckpuffer waechst. Den
             * Dateipuffer dafuer freigeben und danach neu anlegen. */
            heap_caps_free(dp.p);
            dp.p = NULL;
            size_t dcap = dp.cap;
            dp.cap = 0;
            if (fm_7z_datei(z, l->e[i].pfad + 1)) {
                fm_bkf_add(&l->fehl, l->e[i].pfad, FM_BKF_ARCHIV, 0);
                fehlend++;
                continue;
            }
            /* Rest vorher als kleines Stueck hinaus (der Server nimmt Stuecke bis
             * 1 MB): der Puffer beginnt leer und muss seltener wachsen */
            if (h.plen && stueck_senden(&h, h.plen)) { abbruch = 1; break; }
            lesen_t r = { z, 0 };
            h.halten = 1;
            int ok = ms_strom(s, url, an_writer, &r, &a) == 0 && a.status == 200;
            h.halten = 0;
            if (dcap) {
                dp.p = heap_caps_malloc(dcap, MALLOC_CAP_SPIRAM);
                dp.cap = dp.p ? dcap : 0;
            }
            if (a.status == 429) {
                grund_setzen(&h.grund, fm_m("grund_firewall", 0));
                abbruch = 1;
                break;
            }
            if (!ok && r.bytes == 0 && !h.fehler) {                                            /* wie das Plugin: Datei fehlt */
                fm_7z_datei_weg(z);
                fm_bkf_add_http(&l->fehl, l->e[i].pfad, a.status);
                fehlend++;
                if (a.status == 0 && ++ohne_verbindung >= 3) {
                    grund_setzen(&h.grund, fm_m("fw_ms_weg", 1, fm_mt(l->e[i].pfad)));
                    abbruch = 1;
                }
                continue;
            }
            if (!ok || h.fehler) {                                                             /* nie still abgeschnitten */
                if (!h.fehler)
                    grund_setzen(&h.grund, fm_m("fw_lesen_abgebrochen_bei", 4, fm_mt(l->e[i].pfad), fm_mz(a.status),
                                                fm_mz((double)r.bytes), fm_mz((double)l->e[i].groesse)));
                abbruch = 1;
                break;
            }
            ohne_verbindung = 0;
            if (volle_senden(&h)) { abbruch = 1; break; }
        }
        uint8_t sha[32];
        uint64_t g;
        fm_7z_datei_ende(z, sha, &g);
        erf[ne].pfad = l->e[i].pfad;
        erf[ne].groesse = (long long)g;
        for (int k = 0; k < 32; k++) sprintf(erf[ne].sha + 2 * k, "%02x", sha[k]);
        ne++;
    }
    if (abbruch || h.fehler) { melden(h.voll ? "warn" : "error", msno, grund_nehmen(&h.grund, fm_m("fw_lesen_abgebrochen", 0))); goto ende; }
    if (!ne) { melden("error", msno, fm_m("grund_keine_datei_holbar", 0)); goto ende; }
    /* Der Kopf von einigen tausend Dateien braucht noch einmal einige hundert
     * KB - der Dateipuffer wird nicht mehr gebraucht (Durchstich mit Log und
     * Statistik, 4500 Dateien: ohne Freigabe scheiterte der Abschluss). */
    heap_caps_free(dp.p);
    dp.p = NULL;
    uint8_t kopf[32], kk[FM_SFX1_STARTKOPF];
    uint64_t ges;
    int rest = fm_7z_ende(z, kopf, &ges) != 0 || h.fehler || (sfx && fm_sfx1_ende(sfx, kopf, kk) != 0) || h.fehler
               || volle_senden(&h) != 0 || stueck_senden(&h, h.plen) != 0;
    if (sfx) ges = (uint64_t)h.gesamt;
    if (rest) {
        melden(h.voll ? "warn" : "error", msno, grund_nehmen(&h.grund,
               fm_m("fw_archiv_nicht_abschliessbar", 3, fm_mz((double)ne),
                    fm_mz((double)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024)),
                    fm_mz((double)(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024)))));
        goto ende;
    }

    uint8_t th[32];
    char thx[65], fp[65], kb[112], body[512];
    mbedtls_sha256_finish(&h.tail, th);
    for (int k = 0; k < 32; k++) sprintf(thx + 2 * k, "%02x", th[k]);
    fm_bk_inhalt_fp(erf, ne, 1, fp);
    if (sfx) {
        fm_b64u_encode(kk, sizeof kk, kb, sizeof kb);
        snprintf(body, sizeof body,
                 "{\"upload\":\"%s\",\"kopf\":\"%s\",\"size\":%llu,\"sha256\":\"%s\",\"fingerprint\":\"%s\",\"files\":%u,\"vollstaendig\":%d}",
                 h.upload, kb, (unsigned long long)ges, thx, fp, (unsigned)ne, fehlend ? 0 : 1);
    } else {
        fm_b64_encode(kopf, 32, kb, sizeof kb);
        snprintf(body, sizeof body,
                 "{\"upload\":\"%s\",\"head\":\"%s\",\"size\":%llu,\"sha256_tail\":\"%s\",\"fingerprint\":\"%s\",\"files\":%u,\"vollstaendig\":%d}",
                 h.upload, kb, (unsigned long long)ges, thx, fp, (unsigned)ne, fehlend ? 0 : 1);
    }
    int st = 0;
    cJSON *ant = NULL;
    int prc = post_json(&h, "/api/backup/complete.php", body, strlen(body), &st, &ant);
    if (prc == 0 && st == 404 && h.versuche > 1) {
        /* Antwort auf den ersten Versuch verloren, der Server hatte schon
         * abgeschlossen und die Uebertragung geraeumt (Review P2, Punkt 2) */
        melden("warn", msno, fm_m("fw_abschluss_unklar_backup", 0));
    } else if (prc != 0 || st != 200) {
        melden("error", msno, fm_m("grund_abschluss_abgelehnt", 1, fm_mz(st)));
    } else if (cJSON_GetNumberValue(cJSON_GetObjectItem(ant, "known")) == 1) {
        melden("info", msno, fm_m("fw_backup_bekannt", 0));
    } else {
        melden("info", msno, fm_m("fw_backup_erfolgreich", 2, fm_mz((double)ne), fm_mz((double)(ges / 1024))));
    }
    cJSON_Delete(ant);
    if (fehlend) {
        /* Name und Grund der ersten zwei in der Meldung, alle im Detail
         * (fm_bkfehl.h) - vorher standen sie nur im Ringlog */
        char *detail = heap_caps_malloc(FM_BKF_DETAIL_MAX, MALLOC_CAP_SPIRAM);
        if (detail) fm_bkf_detail(&l->fehl, fehlend, detail, FM_BKF_DETAIL_MAX);
        melden_d("warn", msno, fm_bkf_meldung(&l->fehl, fehlend, fehlend + ne), detail);
        heap_caps_free(detail);
    }
ende:
    cJSON_Delete(h.grund);
    heap_caps_free(dp.p);
    fm_7z_frei(z);
    mbedtls_sha256_free(&h.tail);
    heap_caps_free(h.puf);
    heap_caps_free(h.json);
    heap_caps_free(erf);
    heap_caps_free(url);
    fm_7z_mittel_frei();
}

static void sichern(int msno, const fm_ms_t *ms, int stats, int logs)
{
    if (!ms->pass[0]) { melden("error", msno, fm_m("grund_kein_ms_passwort", 0)); return; }
    char basis[64];
    fm_ms_basis(ms, basis, sizeof basis);
    fm_http_sitzung_t *s = fm_http_sitzung_neu(basis, ms->user, ms->pass);
    if (!s) { ohne_speicher(msno, "fw_fuer_verbindung", 0); return; }

    s_fw_rest = FM_FW_BUDGET_S;

    /* 1. Auflisten */
    liste_t l = { 0 };
    const char *dirs[6];
    int nd = fm_bk_verzeichnisse(stats, logs, dirs);
    auflisten(s, &l, dirs, nd);
    fm_agent_sitzung_t *srv = NULL;
    fm_sfx1_t *sfx = NULL;
    char siegel[200];
    if (l.fehler) { melden("error", msno, grund_nehmen(&l.grund, fm_m("fw_lesen_abgebrochen", 0))); goto ende; }
    if (!l.n) { melden("error", msno, fm_m("fw_keine_dateien_gefunden", 0)); goto ende; }

    fm_bk_liste_t *lf = heap_caps_malloc(l.n * sizeof *lf, MALLOC_CAP_SPIRAM);
    if (!lf) { ohne_speicher(msno, "fw_fuer_listen_fp", l.n); goto ende; }
    for (size_t i = 0; i < l.n; i++) lf[i] = (fm_bk_liste_t){ l.e[i].pfad, l.e[i].groesse, l.e[i].datum };
    char lfp[65];
    fm_bk_list_fp(lf, l.n, lfp);
    heap_caps_free(lf);

    /* 2. Loxone-Dateiname (IP und Version vom Miniserver, wie FM::Miniserver) */
    char ip[48], ver[32], lox[64] = "";
    ms_wert(s, "/jdev/cfg/ip", ip, sizeof ip);
    ms_wert(s, "/jdev/cfg/version", ver, sizeof ver);
    long long now = (long long)time(NULL);
    if (fm_bk_loxname(ip, ver, now, s_offset, lox, sizeof lox)) lox[0] = 0;

    /* 2b. Passwort Tresor (Spec 2026-10-21-backup-tresor): nimmt der Server
     * versiegelte Backups an, wird versiegelt - und ohne gueltigen Pin gar
     * nicht gesichert, auch nicht mit dem Miniserver-Passwort. */
    sfx = fm_sfx1_neu(SFX_SEGMENT, psram, heap_caps_free);
    if (!sfx) { ohne_speicher(msno, "fw_fuer_archiv", l.n); goto ende; }
    long long kv = 0;
    int ts = fm_tresor_backup_siegel(sfx, siegel, sizeof siegel, &kv);
    if (ts == 0) { fm_sfx1_frei(sfx); sfx = NULL; }
    else if (ts < 0) { melden("error", msno, fm_m(ts == -1 ? "backup_kein_tresor" : "grund_tresor_ungueltig", 0)); goto ende; }

    /* 3. init im Streaming-Modus */
    srv = fm_agent_sitzung_neu();
    if (!srv) { melden("error", msno, fm_m("fw_nicht_gekoppelt", 0)); goto ende; }
    char scope[24], body[512];
    fm_bk_scope(stats, logs, scope, sizeof scope);
    long long smax = l.summe + l.summe / 1000 + 65536;
    char zusatz[240] = "";
    if (sfx) {
        smax += 25 + 44 * (smax / SFX_SEGMENT + 2);   /* Aufschlag SFX1 */
        snprintf(zusatz, sizeof zusatz, ",\"siegel\":\"%s\",\"key_version\":%lld", siegel, kv);
    }
    snprintf(body, sizeof body, "{\"stream\":1,\"msno\":%d,\"ts\":%lld,\"scope\":\"%s\",\"list_fp\":\"%s\",\"size_max\":%lld%s%s%s%s}",
             msno, now, scope, lfp, smax, lox[0] ? ",\"loxname\":\"" : "", lox, lox[0] ? "\"" : "", zusatz);
    int st = 0;
    cJSON *ant = NULL;
    hoch_t tmp = { .srv = srv };
    if (post_json(&tmp, "/api/backup/init.php", body, strlen(body), &st, &ant) != 0) {
        melden("error", msno, fm_m("fw_server_nicht_erreichbar", 0));
        goto ende;
    }
    if (st == 507) {
        melden("warn", msno, fm_m("nicht_hochgeladen_grund", 1, fm_m("grund_speicher_voll", 0)));
        cJSON_Delete(ant);
        goto ende;
    }
    if (st == 409 && sfx) {
        const char *e = cJSON_GetStringValue(cJSON_GetObjectItem(ant, "error"));
        if (e && !strcmp(e, "kein_tresor")) {
            melden("error", msno, fm_m("grund_kein_tresor", 0));
            cJSON_Delete(ant);
            goto ende;
        }
    }
    if (st != 200) {
        const char *f = cJSON_GetStringValue(cJSON_GetObjectItem(ant, "message"));
        melden("error", msno, fm_m("fw_nicht_hochgeladen_http", 2, f ? fm_mt(f) : fm_m("fw_fehler", 0), fm_mz(st)));
        cJSON_Delete(ant);
        goto ende;
    }
    if (cJSON_GetNumberValue(cJSON_GetObjectItem(ant, "known")) == 1) {
        ESP_LOGI(TAG, "Miniserver %d: unveraendert (Liste bekannt)", msno);
        cJSON_Delete(ant);
        goto ende;
    }
    char up[40];
    const char *u = cJSON_GetStringValue(cJSON_GetObjectItem(ant, "upload"));
    snprintf(up, sizeof up, "%s", u ? u : "");
    cJSON_Delete(ant);

    /* 4./5. Datenstrom und Abschluss */
    strom(msno, ms, s, &l, up, srv, sfx);
ende:
    fm_sfx1_frei(sfx);
    fm_agent_sitzung_ende(srv);
    liste_frei(&l);
    fm_http_sitzung_ende(s);
}

/* ---- Zeitplan und Task ---------------------------------------------------- */

static void versatz_lesen(const fm_ms_t *ms)
{
    long long now = (long long)time(NULL);
    if (s_offset_ts && now - s_offset_ts < 3600) return;
    char basis[64], url[128], w[24];
    fm_ms_basis(ms, basis, sizeof basis);
    snprintf(url, sizeof url, "%s/jdev/cfg/timezoneoffset", basis);
    fm_http_antwort_t a;
    int o;
    if (fm_http_get(url, ms->user, ms->pass, 0, 2048, &a) == 0 && a.status == 200
        && fm_bk_ll_wert(a.body, w, sizeof w) == 0 && fm_bk_tzoffset(w, &o) == 0) {
        s_offset = o;
        s_offset_ts = now;
    }
    fm_http_frei(&a);
}

static fm_ms_t s_ms[FM_MS_MAX];

static uint16_t belegt_maske(const fm_ms_t *ms)
{
    uint16_t m = 0;
    for (int i = 0; i < FM_MS_MAX; i++) if (ms[i].belegt) m |= (uint16_t)(1u << (i + 1));
    return m;
}

static int wunsch(int msno, uint16_t belegt)
{
    taskENTER_CRITICAL(&s_plan_sperre);
    int r = fm_bkplan_wunsch(&s_plan, msno, belegt);
    taskEXIT_CRITICAL(&s_plan_sperre);
    return r;
}

/* Arbeitet die Warteschlange ab, ein Miniserver nach dem anderen. Was waehrend
 * eines Backups dazukommt (Auftrag, Zeitplan), laeuft danach. */
static void abarbeiten(void)
{
    for (;;) {
        taskENTER_CRITICAL(&s_plan_sperre);
        int msno = fm_bkplan_naechster(&s_plan);
        int art = s_plan.art;
        taskEXIT_CRITICAL(&s_plan_sperre);
        if (!msno) return;
        fm_ms_laden(s_ms);
        cJSON *des = fm_agent_desired_kopie();
        const cJSON *sc = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(des, "backup"), "scope");
        int stats = an(cJSON_GetObjectItemCaseSensitive(sc, "stats")), logs = an(cJSON_GetObjectItemCaseSensitive(sc, "logs"));
        cJSON_Delete(des);
        esp_task_wdt_reset();
        if (msno <= FM_MS_MAX && s_ms[msno - 1].belegt) {
            if (art == FM_BKPLAN_PROJEKT) fm_projekt_lauf(msno, &s_ms[msno - 1]);
            else sichern(msno, &s_ms[msno - 1], stats, logs);
        }
        memset(s_ms, 0, sizeof s_ms);   /* Zugangsdaten nicht laenger als noetig im RAM */
        taskENTER_CRITICAL(&s_plan_sperre);
        fm_bkplan_fertig(&s_plan);
        taskEXIT_CRITICAL(&s_plan_sperre);
    }
}

static int wartet(void)
{
    taskENTER_CRITICAL(&s_plan_sperre);
    int w = s_plan.warte != 0 || s_plan.warte_p != 0;
    taskEXIT_CRITICAL(&s_plan_sperre);
    return w;
}

static void backup_task(void *arg)
{
    (void)arg;
    esp_task_wdt_add(NULL);
    for (;;) {
        for (int i = 0; i < 30; i++) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_task_wdt_reset();
            if (wartet()) break;
        }
        long long now = (long long)time(NULL);
        if (now < 1700000000 || !fm_net_hat_netz()) continue;
        uint16_t belegt = 0;
        if (fm_ms_laden(s_ms) > 0) {
            belegt = belegt_maske(s_ms);
            for (int i = 0; i < FM_MS_MAX; i++) if (s_ms[i].belegt) { versatz_lesen(&s_ms[i]); break; }
        }
        memset(s_ms, 0, sizeof s_ms);
        cJSON *des = fm_agent_desired_kopie();
        const char *cron = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(des, "backup"), "cron"));
        char c[64] = "";
        if (cron) snprintf(c, sizeof c, "%s", cron);
        cJSON_Delete(des);
        if (c[0]) {
            if (s_zuletzt < 0) s_zuletzt = now;   /* erster Start: nur Bezugspunkt, wie fm_backup.pl */
            else if (fm_cron_due(c, now, s_zuletzt, s_offset)) {
                s_zuletzt = now;
                wunsch(0, belegt);   /* alle eingerichteten, einer nach dem anderen */
            }
        }
        abarbeiten();
    }
}

void fm_backup_start(void)
{
    xTaskCreate(backup_task, "fm_backup", 12288, NULL, 3, NULL);
}

/* Auftrag backup_now (aus dem Sync-Task): einreihen, Quittung sofort */
int fm_backup_auftrag(int msno, char *r, size_t cap)
{
    static fm_ms_t ms[FM_MS_MAX];
    fm_ms_laden(ms);
    uint16_t belegt = belegt_maske(ms);
    memset(ms, 0, sizeof ms);
    switch (wunsch(msno > 0 ? msno : 0, belegt)) {
    case FM_BKPLAN_GESTARTET:  fm_jobs_meldung(r, cap, fm_m("job_backup_gestartet", 0)); return 1;
    case FM_BKPLAN_EINGEREIHT: fm_jobs_meldung(r, cap, fm_m("job_backup_eingereiht", 0)); return 1;
    case FM_BKPLAN_SCHON:      fm_jobs_meldung(r, cap, fm_m("job_backup_schon", 0)); return 1;
    default:                   fm_jobs_meldung(r, cap, fm_m("job_ms_nicht_eingerichtet", 0)); return 0;
    }
}

/* Projektpruefung einreihen (fm_projekt; Collect- und Sync-Task) - eigener
 * Puffer je Aufruf, weil zwei Tasks gleichzeitig hier ankommen koennen */
static int projekt_einreihen(int msno, int erneut)
{
    fm_ms_t *ms = heap_caps_calloc(FM_MS_MAX, sizeof *ms, MALLOC_CAP_SPIRAM);
    if (!ms) return FM_BKPLAN_NICHTS;
    fm_ms_laden(ms);
    uint16_t belegt = belegt_maske(ms);
    memset(ms, 0, FM_MS_MAX * sizeof *ms);   /* Zugangsdaten nicht laenger als noetig im RAM */
    heap_caps_free(ms);
    msno = msno > 0 ? msno : 0;
    taskENTER_CRITICAL(&s_plan_sperre);
    int r = erneut ? fm_bkplan_erneut(&s_plan, FM_BKPLAN_PROJEKT, msno, belegt)
                   : fm_bkplan_wunsch_art(&s_plan, FM_BKPLAN_PROJEKT, msno, belegt);
    taskEXIT_CRITICAL(&s_plan_sperre);
    return r;
}

int fm_backup_projekt(int msno) { return projekt_einreihen(msno, 0); }

int fm_backup_projekt_erneut(int msno) { return projekt_einreihen(msno, 1); }

void fm_backup_status(cJSON *o)
{
    cJSON *b = cJSON_AddObjectToObject(o, "backup");
    char letzt[sizeof s_letzt];
    taskENTER_CRITICAL(&s_plan_sperre);
    fm_bkplan_t p = s_plan;
    memcpy(letzt, s_letzt, sizeof letzt);
    taskEXIT_CRITICAL(&s_plan_sperre);
    cJSON_AddBoolToObject(b, "laeuft", fm_bkplan_laeuft(&p));
    cJSON_AddNumberToObject(b, "aktiv", p.aktiv);
    cJSON_AddNumberToObject(b, "wartend", p.warte | p.warte_p);
    cJSON_AddStringToObject(b, "art", p.aktiv ? (p.art == FM_BKPLAN_PROJEKT ? "projekt" : "backup") : "");
    cJSON_AddStringToObject(b, "letzte", letzt);
    cJSON_AddNumberToObject(b, "versatz_s", s_offset);
    cJSON_AddNumberToObject(b, "versatz_ts", (double)s_offset_ts);
    cJSON_AddNumberToObject(b, "bezug", (double)s_zuletzt);
    cJSON_AddNumberToObject(b, "dateipuffer_kb", (double)(s_dp_cap / 1024));
}
