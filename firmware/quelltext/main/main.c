/* SmartFleet-Client fuer ESP32 - Einstieg. */
#include "esp_chip_info.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include "fm_net.h"
#include "fm_web.h"
#include "fm_agent.h"
#include "fm_rpc_geraet.h"
#include "fm_absturz_geraet.h"

static const char *TAG = "fm_main";

void app_main(void)
{
    fm_rpc_ringlog_start();   /* vor dem ersten Log: log.tail der Fernwartung (P4b) */
    fm_absturz_beim_start();
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    ESP_LOGI(TAG, "SmartFleet-Client %s, %s, Revision %d, PSRAM %u Byte, %s",
             CONFIG_FM_FW_VERSION, CONFIG_IDF_TARGET, chip.revision,
             (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM),
#if CONFIG_FM_DEV_OTA
             "Entwicklungs-Build"
#else
             "Release-Build"
#endif
    );
    if (fm_nvs_init() != 0) ESP_LOGE(TAG, "NVS nicht nutzbar");
    if (fm_net_start() != 0) ESP_LOGE(TAG, "Netz nicht gestartet");
    if (fm_web_start() != 0) ESP_LOGE(TAG, "Einrichtungsseite nicht gestartet");
    if (fm_agent_start() != 0) ESP_LOGE(TAG, "Sync und Sammler nicht gestartet");
}
