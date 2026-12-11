/* Verbindungswaechter (2026-10-09): Der Netzwaechter in fm_net greift nur im
 * WLAN-Betrieb ohne Adresse. Ein haengender W5500 im LAN-Betrieb liess das
 * Geraet ueber eine Stunde offline, bis jemand den Strom trennte. Hier zaehlt
 * jede HTTP-Antwort (Server oder Miniserver); bleibt sie 15 Minuten aus,
 * startet das Geraet neu. Der Grund ueberlebt den Neustart im RTC-Speicher
 * und wird danach einmal gemeldet. */
#include "fm_waechter.h"
#include "fm_absturz_geraet.h"
#include "fm_agent.h"
#include "fm_kopplung.h"
#include "fm_net.h"
#include "fm_netprobe.h"
#include "fm_wa.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdint.h>

#define MAGIC 0x57414348u   /* "WACH" */

static const char *TAG = "fm_waechter";
static fm_wa_t s_wa;
static portMUX_TYPE s_sperre = portMUX_INITIALIZER_UNLOCKED;
static esp_timer_handle_t s_timer;
static RTC_NOINIT_ATTR uint32_t s_rtc_grund;

static long long laufzeit_s(void) { return (long long)(esp_timer_get_time() / 1000000); }

void fm_waechter_ok(void)
{
    long long t = laufzeit_s();
    taskENTER_CRITICAL(&s_sperre);
    fm_wa_ok(&s_wa, t);
    taskEXIT_CRITICAL(&s_sperre);
    fm_netprobe_ok();   /* dieselbe Antwort besteht eine Probezeit */
}

static void pruefen(void *arg)
{
    (void)arg;
    /* scharf nur gekoppelt und ausserhalb der Einrichtung - sonst gibt es
     * niemanden, der antworten koennte */
    int scharf = fm_gekoppelt() && !fm_net_ap_offen();
    long long t = laufzeit_s();
    taskENTER_CRITICAL(&s_sperre);
    int faellig = fm_wa_pruefen(&s_wa, t, scharf);
    taskEXIT_CRITICAL(&s_sperre);
    if (!faellig) return;
    ESP_LOGE(TAG, "Seit %d s keine Antwort von Server oder Miniserver - Neustart", FM_WA_GRENZE_S);
    s_rtc_grund = MAGIC;
    esp_restart();
}

void fm_waechter_start(void)
{
    if (s_rtc_grund == MAGIC && esp_reset_reason() == ESP_RST_SW) {
        fm_agent_meldung("warn", "gateway", 0, fm_m("fw_waechter_neustart", 0));
    }
    s_rtc_grund = 0;
    fm_absturz_melden();
    fm_wa_start(&s_wa, laufzeit_s());
    const esp_timer_create_args_t a = { .callback = pruefen, .name = "waechter" };
    if (esp_timer_create(&a, &s_timer) == ESP_OK) esp_timer_start_periodic(s_timer, 30 * 1000000LL);
}

void fm_waechter_status(cJSON *o)
{
    long long t = laufzeit_s();
    taskENTER_CRITICAL(&s_sperre);
    long long seit = t - s_wa.letzte_ok;
    taskEXIT_CRITICAL(&s_sperre);
    cJSON *w = cJSON_AddObjectToObject(o, "waechter");
    cJSON_AddNumberToObject(w, "ohne_antwort_s", (double)seit);
}
