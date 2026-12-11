/* Absturz-Aufzeichnung (2026-10-12): haengt sich per --wrap vor den
 * Panic-Handler von ESP-IDF, merkt sich Art, Kern, Adresse und Backtrace im
 * RTC-Speicher und schreibt sie nach dem Neustart einmal ins Protokoll
 * (Ringlog, log.tail der Fernwartung). Aufloesen mit addr2line gegen das ELF
 * des laufenden Images. */
#include "fm_absturz_geraet.h"
#include "fm_absturz.h"
#include "fm_agent.h"
#include "esp_attr.h"
#include "esp_cpu_utils.h"
#include "esp_debug_helpers.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_private/panic_internal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "xtensa_context.h"

static const char *TAG = "fm_absturz";
static RTC_NOINIT_ATTR fm_absturz_t s_absturz;

void __real_esp_panic_handler(panic_info_t *info);

/* Laeuft im Panic-Kontext, Flash-Cache womoeglich aus: nur IRAM und RTC */
void IRAM_ATTR __wrap_esp_panic_handler(panic_info_t *info)
{
    uint32_t pc[FM_ABSTURZ_TIEFE];
    int n = 0;
    const XtExcFrame *f = (const XtExcFrame *)info->frame;
    if (f) {
        esp_backtrace_frame_t fr = { .pc = f->pc, .sp = f->a1, .next_pc = f->a0, .exc_frame = (void *)f };
        pc[n++] = esp_cpu_process_stack_pc(fr.pc);
        while (n < FM_ABSTURZ_TIEFE && fr.next_pc != 0 && esp_backtrace_get_next_frame(&fr))
            pc[n++] = esp_cpu_process_stack_pc(fr.pc);
    }
    TaskHandle_t t = xTaskGetCurrentTaskHandleForCore(info->core);
    fm_absturz_setzen(&s_absturz, info->core, (int)info->exception, (uint32_t)info->addr,
                      t ? pcTaskGetName(t) : NULL, pc, n);
    __real_esp_panic_handler(info);
}

static fm_absturz_t s_kopie;   /* fuer die Meldung an den Server, die erst nach dem Start des Agenten geht */
static int s_kopie_gueltig;

void fm_absturz_beim_start(void)
{
    esp_reset_reason_t g = esp_reset_reason();
    if (fm_absturz_gueltig(&s_absturz)
        && (g == ESP_RST_PANIC || g == ESP_RST_INT_WDT || g == ESP_RST_TASK_WDT || g == ESP_RST_WDT)) {
        char z[240];
        fm_absturz_text(&s_absturz, z, sizeof z);
        ESP_LOGE(TAG, "%s", z);
        s_kopie = s_absturz;
        s_kopie_gueltig = 1;
    }
    fm_absturz_loeschen(&s_absturz);
}

/* Eigene Meldung des Gateways nach Panik, Watchdog oder Unterspannung
 * (Review P1a); geht mit dem naechsten Sync an den Systemstatus. */
void fm_absturz_melden(void)
{
    cJSON *m = fm_absturz_meldung_m((int)esp_reset_reason(), s_kopie_gueltig ? &s_kopie : NULL);
    if (m) fm_agent_meldung("warn", "gateway", 0, m);
}
