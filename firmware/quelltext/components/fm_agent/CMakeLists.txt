idf_component_register(SRCS "fm_http.c" "fm_ms.c" "fm_kopplung.c" "fm_sync.c" "fm_collect.c" "fm_update.c" "fm_backup.c" "fm_7z_mittel.c" "fm_projekt.c" "fm_inflate_mittel.c" "fm_chart_schritt.c" "fm_waechter.c" "fm_tresor_geraet.c" "fm_rpc_geraet.c" "fm_absturz_geraet.c" "fm_netprobe.c"
                       INCLUDE_DIRS "."
                       REQUIRES lwip esp_http_client esp-tls mbedtls json espressif__libsodium fm_core fm_net esp_timer esp_driver_tsens app_update)
# Absturz-Aufzeichnung: eigener Handler vor dem Panic-Handler von ESP-IDF
target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
