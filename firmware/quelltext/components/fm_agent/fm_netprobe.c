/* Probezeit nach einer Netzaenderung (Spec 2026-10-11-esp32-p4b-fernwartung,
 * 14). Die neue Konfiguration gilt nach dem Neustart auf Probe: die erste
 * HTTP-Antwort von Server oder Miniserver (dieselbe Quelle wie der
 * Verbindungswaechter) behaelt sie, ohne Antwort nach 300 s stellt das Geraet
 * die bisherige wieder her und startet neu. Das Ergebnis geht als Meldung
 * (src "netz") an den Server und steht in /api/status. */
#include "fm_netprobe.h"
#include "fm_agent.h"
#include "fm_net.h"
#include "fm_nvs.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>

static const char *TAG = "fm_netprobe";
static fm_np_t s_np;
static portMUX_TYPE s_sperre = portMUX_INITIALIZER_UNLOCKED;
static esp_timer_handle_t s_timer;
static volatile int s_antwort;            /* von fm_netprobe_ok, verarbeitet im Takt */
static int s_ergebnis;                    /* 0 keins, 1 uebernommen, 2 zurueckgefallen (seit dem Start) */
static long long s_dauer;

static long long laufzeit_s(void) { return (long long)(esp_timer_get_time() / 1000000); }

void fm_netprobe_ok(void)
{
    if (s_np.aktiv) s_antwort = 1;
}

static void takt(void *arg)
{
    (void)arg;
    long long t = laufzeit_s(), dauer = 0;
    int bestanden = 0, faellig = 0;
    taskENTER_CRITICAL(&s_sperre);
    if (s_antwort) bestanden = fm_np_ok(&s_np, t, &dauer);
    else faellig = fm_np_pruefen(&s_np, t, !fm_net_ap_offen());
    int aktiv = s_np.aktiv;
    taskEXIT_CRITICAL(&s_sperre);
    if (bestanden) {
        fm_nvs_netz_probe_ende();
        s_ergebnis = 1;
        s_dauer = dauer;
        ESP_LOGI(TAG, "Neue Netzeinstellungen uebernommen (erste Antwort nach %lld s)", dauer);
        fm_agent_meldung("info", "netz", 0, fm_m("fw_netz_uebernommen", 1, fm_mz((double)dauer)));
    } else if (faellig) {
        ESP_LOGE(TAG, "%d s ohne Antwort von Server und Miniserver - bisherige Netzeinstellungen, Neustart", FM_NP_GRENZE_S);
        fm_nvs_netz_zurueck();
        fm_nvs_set_u8("n_zurueck", 1);
        esp_restart();
    }
    if (!aktiv && s_timer) esp_timer_stop(s_timer);
}

void fm_netprobe_start(void)
{
    uint8_t v = 0;
    if (fm_nvs_get_u8("n_zurueck", &v) == 0 && v == 1) {
        fm_nvs_erase_key("n_zurueck");
        s_ergebnis = 2;
        fm_agent_meldung("warn", "netz", 0, fm_m("fw_netz_verworfen", 0));
    }
    v = 0;
    if (fm_nvs_get_u8("n_probe", &v) != 0 || v != 1) return;
    ESP_LOGW(TAG, "Neue Netzeinstellungen auf Probe (%d s)", FM_NP_GRENZE_S);
    fm_np_start(&s_np, laufzeit_s());
    const esp_timer_create_args_t a = { .callback = takt, .name = "netzprobe" };
    if (esp_timer_create(&a, &s_timer) == ESP_OK) esp_timer_start_periodic(s_timer, 2 * 1000000LL);
}

int fm_netprobe_uebernehmen(const fm_netcfg_t *c)
{
    return fm_nvs_netz_probe(c);
}

void fm_netprobe_abbrechen(void)
{
    taskENTER_CRITICAL(&s_sperre);
    s_np.aktiv = 0;
    taskEXIT_CRITICAL(&s_sperre);
    fm_nvs_netz_probe_ende();
}

void fm_netprobe_status(cJSON *o)
{
    long long t = laufzeit_s();
    taskENTER_CRITICAL(&s_sperre);
    int aktiv = s_np.aktiv;
    long long rest = fm_np_rest(&s_np, t);
    taskEXIT_CRITICAL(&s_sperre);
    cJSON *p = cJSON_AddObjectToObject(o, "netzprobe");
    cJSON_AddBoolToObject(p, "laeuft", aktiv);
    cJSON_AddNumberToObject(p, "rest_s", (double)rest);
    cJSON_AddStringToObject(p, "ergebnis", s_ergebnis == 1 ? "uebernommen" : s_ergebnis == 2 ? "zurueck" : "");
    if (s_ergebnis == 1) cJSON_AddNumberToObject(p, "dauer_s", (double)s_dauer);
}
