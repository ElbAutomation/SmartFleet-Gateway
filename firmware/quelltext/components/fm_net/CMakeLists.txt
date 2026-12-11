idf_component_register(SRCS "fm_net.c" "fm_nvs.c" "fm_dns.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_wifi esp_netif esp_event esp_timer nvs_flash esp_eth
                                esp_driver_gpio esp_driver_spi json espressif__mdns fm_core)
