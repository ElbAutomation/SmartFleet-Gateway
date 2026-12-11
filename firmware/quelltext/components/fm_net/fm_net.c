#include "fm_net.h"
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "driver/gpio.h"
#include "mdns.h"
#include "cJSON.h"
#include <stdlib.h>
#include "sdkconfig.h"
#if CONFIG_FM_HAS_ETH
#include "esp_eth.h"
#include "driver/spi_master.h"
#endif

static const char *TAG = "fm_net";

#define BIT_IP   BIT0
#define BIT_FAIL BIT1

static EventGroupHandle_t s_ev;
static esp_netif_t *s_sta, *s_ap;
static char s_ssid_ap[20], s_mdns[24], s_ip[16];
static volatile int s_netz, s_test, s_ap_offen, s_grund, s_betrieb_wlan, s_sta_aktiv;
/* Erfolgreicher Netztest ohne "Uebernehmen": beim Schliessen des
 * Einrichtungs-WLANs zurueck auf das gespeicherte Netz (Review P1a) */
static volatile int s_test_offen, s_zurueck;
static volatile int64_t s_ap_bis;           /* esp_timer-Zeit in us, 0 = dauerhaft */
static esp_timer_handle_t s_ap_timer, s_reconnect_timer, s_waechter_timer;
static int64_t s_ohne_netz_seit;   /* us; WLAN-Betrieb ohne Adresse seit */
static int s_backoff_s = 1;
static fm_stufe_t s_stufe;

#if CONFIG_FM_HAS_ETH
static esp_netif_t *s_eth;
static esp_eth_handle_t s_eth_handle;
static int s_eth_statisch;
#endif

/* ------------------------------------------------------------------ Zustand */

fm_stufe_t fm_state_stufe(void)
{
    fm_netcfg_t c;
    uint8_t s2 = 0;
    if (fm_nvs_netz_lesen(&c) != 0) return FM_S1;
    memset(&c, 0, sizeof c);
    if (fm_nvs_get_u8("stufe2", &s2) == 0 && s2 == 1) return FM_S3;
    return FM_S2;
}

int fm_state_stufe2_abschliessen(void)
{
    return fm_nvs_set_u8("stufe2", 1);
}

/* ---------------------------------------------------------------- Hilfen */

static void namen(void)
{
    uint8_t mac[6];
    esp_efuse_mac_get_default(mac);
    snprintf(s_ssid_ap, sizeof s_ssid_ap, "SmartFleet-%02X%02X", mac[4], mac[5]);
    snprintf(s_mdns, sizeof s_mdns, "smartfleet-%02x%02x", mac[4], mac[5]);
}

static void mdns_starten(void)
{
    static int laeuft;
    if (laeuft || mdns_init() != ESP_OK) return;
    mdns_hostname_set(s_mdns);
    mdns_instance_name_set("SmartFleet-Gateway");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
    laeuft = 1;
}

/* Drei Quellen fuer die Uhr (Review W3): pool.ntp.org, der NTP-Server aus
 * DHCP (Option 42) und der Router. In Netzen, die NTP nach aussen sperren,
 * kaeme sonst nie eine gueltige Uhr - und ohne sie keine Kopplung, kein Sync.
 * Vor dem ersten DHCP starten, sonst geht Option 42 des ersten Lease verloren. */
static void sntp_starten(void)
{
    static int laeuft;
    if (laeuft) return;
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    cfg.server_from_dhcp = true;
    cfg.renew_servers_after_new_IP = true;
    cfg.index_of_first_server = 1;
    cfg.ip_event_to_renew = IP_EVENT_STA_GOT_IP;
    if (esp_netif_sntp_init(&cfg) == ESP_OK) laeuft = 1;
}

static void sntp_router(const esp_netif_ip_info_t *ip)
{
    ip_addr_t gw = IPADDR4_INIT(ip->gw.addr);
    if (ip->gw.addr) esp_sntp_setserver(2, &gw);
}

static void ap_konfigurieren(void)
{
    wifi_config_t ap;
    memset(&ap, 0, sizeof ap);
    size_t n = strlen(s_ssid_ap);
    memcpy(ap.ap.ssid, s_ssid_ap, n);
    ap.ap.ssid_len = (uint8_t)n;
    memcpy(ap.ap.password, FM_AP_PASSWORT, strlen(FM_AP_PASSWORT));
    ap.ap.max_connection = 2;
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap.ap.channel = 1;
    esp_wifi_set_config(WIFI_IF_AP, &ap);
}

/* WLAN-Modus aus dem Zustand ableiten. Solange das Einrichtungs-WLAN offen ist,
 * IMMER AP+STA (der Client-Teil darf ruhen): ein Wechsel AP <-> APSTA startet
 * den AP neu, wirft alle Teilnehmer hinaus und verliert die laufende Antwort
 * (am Board gesehen: "error in send : 113" beim Netze-Suchen). */
static SemaphoreHandle_t s_modus_mux;   /* Webserver, Taster, AP-Timer und Netztest rufen modus_setzen (Review P1a) */

static void modus_setzen_gesperrt(void);
static void modus_setzen(void)
{
    if (s_modus_mux) xSemaphoreTakeRecursive(s_modus_mux, portMAX_DELAY);
    modus_setzen_gesperrt();
    if (s_modus_mux) xSemaphoreGiveRecursive(s_modus_mux);
}

static void modus_setzen_gesperrt(void)
{
    static int ap_konfiguriert;
    wifi_mode_t m = s_ap_offen ? WIFI_MODE_APSTA : (s_sta_aktiv ? WIFI_MODE_STA : WIFI_MODE_NULL);
    if (m == WIFI_MODE_NULL) {
        esp_wifi_stop();
        ap_konfiguriert = 0;
        return;
    }
    wifi_mode_t jetzt = WIFI_MODE_NULL;
    if (esp_wifi_get_mode(&jetzt) != ESP_OK || jetzt != m) esp_wifi_set_mode(m);
    /* Die AP-Einstellung nur beim Oeffnen setzen: esp_wifi_set_config(WIFI_IF_AP)
     * startet den AP neu und trennt alle Teilnehmer (am Board gesehen beim
     * Start des Verbindungstests). */
    if (s_ap_offen && !ap_konfiguriert) {
        ap_konfigurieren();
        ap_konfiguriert = 1;
    }
    if (!s_ap_offen) ap_konfiguriert = 0;
    esp_wifi_start();
    /* Kein Modem-Schlaf: das Geraet haengt an 24 V. Mit Schlaf verpasste es
     * Verbindungsanfragen (am Board: 16 s fuer den TCP-Aufbau, Ping bis 490 ms). */
    esp_wifi_set_ps(WIFI_PS_NONE);
}

/* Client-Teil auf ein WLAN einstellen (Betrieb und Verbindungstest). */
static void sta_setzen(const fm_netcfg_t *c)
{
    wifi_config_t sta;
    memset(&sta, 0, sizeof sta);
    memcpy(sta.sta.ssid, c->ssid, strlen(c->ssid));
    memcpy(sta.sta.password, c->pass, strlen(c->pass));
    sta.sta.threshold.authmode = c->pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    /* Bei mehreren APs (Mesh) den staerksten nehmen, nicht den ersten gefundenen:
     * am Board hing der Client nach einem Neustart am fernen AP (-80 statt -33 dBm). */
    sta.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    sta.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    esp_wifi_set_config(WIFI_IF_STA, &sta);
    memset(&sta, 0, sizeof sta);
}

/* Eine bestehende Verbindung trennen und das Ereignis abwarten. Kaeme es erst
 * waehrend des naechsten Verbindungsversuchs an, braeche es diesen ab - am
 * Board meldete der Test im Betrieb dann "Passwort falsch". Nur mit s_test,
 * sonst plante die Ereignisbehandlung ein Wiederverbinden ein. */
static void trennen_und_warten(void)
{
    int verbunden = s_betrieb_wlan && s_netz;
    xEventGroupClearBits(s_ev, BIT_IP | BIT_FAIL);
    esp_wifi_disconnect();
    if (verbunden) xEventGroupWaitBits(s_ev, BIT_FAIL, pdTRUE, pdFALSE, pdMS_TO_TICKS(3000));
    xEventGroupClearBits(s_ev, BIT_IP | BIT_FAIL);
}

static const char *grund_text(int r)
{
    switch (r) {
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
        return "nicht_gefunden";
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
        return "passwort";
    default:
        return "verbindung";
    }
}

/* -------------------------------------------------------------- Ereignisse */

#if CONFIG_FM_DEV_OTA
static int64_t s_pause_bis;     /* Entwicklung: simulierter WLAN-Ausfall bis (us) */

#if CONFIG_FM_HAS_ETH
static esp_timer_handle_t s_eth_pause_timer;
static void eth_wieder(void *arg)
{
    (void)arg;
    ESP_LOGW(TAG, "Entwicklung: LAN-Ausfall vorbei, Treiber laeuft wieder");
    esp_eth_start(s_eth_handle);
}
#endif

void fm_net_dev_pause(int sekunden)
{
#if CONFIG_FM_HAS_ETH
    /* LAN: Treiber anhalten - kommt dem haengenden W5500 am naechsten (keine
     * ARP-Antwort mehr); fuer den Durchstich des Verbindungswaechters */
    if (!s_betrieb_wlan && s_eth_handle) {
        if (!s_eth_pause_timer) {
            const esp_timer_create_args_t a = { .callback = eth_wieder, .name = "eth_pause" };
            if (esp_timer_create(&a, &s_eth_pause_timer) != ESP_OK) return;
        }
        ESP_LOGW(TAG, "Entwicklung: LAN-Ausfall fuer %d s simuliert", sekunden);
        esp_eth_stop(s_eth_handle);
        esp_timer_start_once(s_eth_pause_timer, (uint64_t)sekunden * 1000000);
        return;
    }
#endif
    if (!s_betrieb_wlan) return;
    s_pause_bis = esp_timer_get_time() + (int64_t)sekunden * 1000000;
    ESP_LOGW(TAG, "Entwicklung: WLAN-Ausfall fuer %d s simuliert", sekunden);
    esp_wifi_disconnect();
}
#endif

static void reconnect(void *arg)
{
    (void)arg;
#if CONFIG_FM_DEV_OTA
    int64_t rest = s_pause_bis - esp_timer_get_time();
    if (rest > 0) {
        esp_timer_stop(s_reconnect_timer);
        esp_timer_start_once(s_reconnect_timer, (uint64_t)rest);
        return;
    }
#endif
    if (s_betrieb_wlan && !s_test) esp_wifi_connect();
}

/* Netzwaechter: Bleibt das Geraet im WLAN-Betrieb ohne Adresse - verbunden,
 * aber ohne DHCP-Antwort, oder ein Verbindungsversuch scheiterte ohne
 * Ereignis -, kaeme sonst nie ein neuer Versuch. Am Board: nach einem
 * Neustart ueber 12 min ohne Adresse. */
#define WAECHTER_S 90
static void waechter(void *arg)
{
    (void)arg;
    if (!s_betrieb_wlan || s_test || s_netz) return;
#if CONFIG_FM_DEV_OTA
    if (s_pause_bis > esp_timer_get_time()) return;
#endif
    if (esp_timer_get_time() - s_ohne_netz_seit < (int64_t)WAECHTER_S * 1000000) return;
    ESP_LOGW(TAG, "Seit %d s ohne Adresse - WLAN-Verbindung wird neu aufgebaut", WAECHTER_S);
    s_ohne_netz_seit = esp_timer_get_time();
    esp_timer_stop(s_reconnect_timer);
    esp_wifi_disconnect();
    esp_wifi_connect();
}

static void ap_zu(void *arg)
{
    (void)arg;
    if (s_stufe == FM_S1) return;   /* unkonfiguriert bleibt es offen */
    s_ap_offen = 0;
    s_ap_bis = 0;
    modus_setzen();
    if (s_test_offen) s_zurueck = 1;   /* erledigt der Taster-Task: hier (esp_timer) nicht blockieren */
    ESP_LOGI(TAG, "Einrichtungs-WLAN geschlossen");
}

static void ereignis(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *d = data;
        s_grund = d->reason;
        if ((s_betrieb_wlan || s_test) && s_netz) s_ohne_netz_seit = esp_timer_get_time();
        if (s_betrieb_wlan || s_test) s_netz = 0;
        ESP_LOGW(TAG, "WLAN nicht verbunden, Grund %d", d->reason);
        if (s_test) {
            xEventGroupSetBits(s_ev, BIT_FAIL);
            return;
        }
        if (s_betrieb_wlan) {
            esp_timer_stop(s_reconnect_timer);
            esp_timer_start_once(s_reconnect_timer, (uint64_t)s_backoff_s * 1000000ULL);
            s_backoff_s = s_backoff_s * 2 > 60 ? 60 : s_backoff_s * 2;
        }
    } else if (base == IP_EVENT && (id == IP_EVENT_STA_GOT_IP || id == IP_EVENT_ETH_GOT_IP)) {
        const ip_event_got_ip_t *e = data;
        snprintf(s_ip, sizeof s_ip, IPSTR, IP2STR(&e->ip_info.ip));
        s_netz = 1;
        s_backoff_s = 1;
        xEventGroupSetBits(s_ev, BIT_IP);
        ESP_LOGI(TAG, "Netz da: %s", s_ip);
        mdns_starten();
        sntp_starten();
        sntp_router(&e->ip_info);
    }
#if CONFIG_FM_HAS_ETH
    else if (base == ETH_EVENT && id == ETHERNET_EVENT_CONNECTED) {
        ESP_LOGI(TAG, "LAN-Link da");
        if (s_eth_statisch) {
            esp_netif_ip_info_t info;
            if (esp_netif_get_ip_info(s_eth, &info) == ESP_OK) snprintf(s_ip, sizeof s_ip, IPSTR, IP2STR(&info.ip));
            s_netz = 1;
            xEventGroupSetBits(s_ev, BIT_IP);
            mdns_starten();
            sntp_starten();
        }
    } else if (base == ETH_EVENT && id == ETHERNET_EVENT_DISCONNECTED) {
        s_netz = 0;
        ESP_LOGW(TAG, "LAN-Link weg");
    }
#endif
}

/* -------------------------------------------------------------------- LAN */

#if CONFIG_FM_HAS_ETH
static int eth_init(void)
{
    if (s_eth_handle) return 0;
    gpio_install_isr_service(0);
    spi_bus_config_t bus = { .miso_io_num = CONFIG_FM_ETH_MISO, .mosi_io_num = CONFIG_FM_ETH_MOSI,
                             .sclk_io_num = CONFIG_FM_ETH_SCLK, .quadwp_io_num = -1, .quadhd_io_num = -1 };
    if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return -1;
    spi_device_interface_config_t dev = { .mode = 0, .clock_speed_hz = 20 * 1000 * 1000,
                                          .queue_size = 20, .spics_io_num = CONFIG_FM_ETH_CS };
    eth_w5500_config_t w5500 = ETH_W5500_DEFAULT_CONFIG(SPI2_HOST, &dev);
    w5500.int_gpio_num = CONFIG_FM_ETH_INT;
    eth_mac_config_t macc = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phyc = ETH_PHY_DEFAULT_CONFIG();
    phyc.reset_gpio_num = CONFIG_FM_ETH_RST;
    esp_eth_mac_t *mac = esp_eth_mac_new_w5500(&w5500, &macc);
    esp_eth_phy_t *phy = esp_eth_phy_new_w5500(&phyc);
    esp_eth_config_t cfg = ETH_DEFAULT_CONFIG(mac, phy);
    if (esp_eth_driver_install(&cfg, &s_eth_handle) != ESP_OK) return -1;
    uint8_t m[6];
    esp_read_mac(m, ESP_MAC_ETH);
    esp_eth_ioctl(s_eth_handle, ETH_CMD_S_MAC_ADDR, m);
    esp_netif_config_t nc = ESP_NETIF_DEFAULT_ETH();
    s_eth = esp_netif_new(&nc);
    esp_netif_attach(s_eth, esp_eth_new_netif_glue(s_eth_handle));
    return 0;
}

static int eth_starten(const fm_netcfg_t *c)
{
    if (eth_init() != 0) return -1;
    s_eth_statisch = !c->dhcp;
    if (s_eth_statisch) {
        esp_netif_ip_info_t info;
        memset(&info, 0, sizeof info);
        if (esp_netif_str_to_ip4(c->ip, &info.ip) != ESP_OK || esp_netif_str_to_ip4(c->maske, &info.netmask) != ESP_OK
            || esp_netif_str_to_ip4(c->gateway, &info.gw) != ESP_OK) return -1;
        esp_netif_dhcpc_stop(s_eth);
        esp_netif_set_ip_info(s_eth, &info);
        if (c->dns[0]) {
            esp_netif_dns_info_t dns;
            memset(&dns, 0, sizeof dns);
            if (esp_netif_str_to_ip4(c->dns, &dns.ip.u_addr.ip4) == ESP_OK) {
                dns.ip.type = ESP_IPADDR_TYPE_V4;
                esp_netif_set_dns_info(s_eth, ESP_NETIF_DNS_MAIN, &dns);
            }
        }
    } else {
        esp_netif_dhcpc_start(s_eth);
    }
    return esp_eth_start(s_eth_handle) == ESP_OK ? 0 : -1;
}
#endif

int fm_net_hat_lan_hardware(void)
{
#if CONFIG_FM_HAS_ETH
    return 1;
#else
    return 0;
#endif
}

/* ------------------------------------------------------------------ Taster */

/* Netz wie gespeichert, nach einem erfolgreichen, nicht uebernommenen Test */
static void betrieb_wiederherstellen(void)
{
    fm_netcfg_t c;
    s_test_offen = 0;
    if (fm_nvs_netz_lesen(&c) != 0) return;
    ESP_LOGI(TAG, "Netztest nicht uebernommen - zurueck auf das gespeicherte Netz");
    s_test = 1;   /* wie fm_net_test: sonst plante die Ereignisbehandlung ein Wiederverbinden ein */
    trennen_und_warten();
    s_test = 0;
    if (!strcmp(c.modus, "wlan")) {
        s_betrieb_wlan = 1;
        s_sta_aktiv = 1;
        modus_setzen();
        sta_setzen(&c);
        esp_wifi_connect();
    } else {
        s_sta_aktiv = 0;
        modus_setzen();
#if CONFIG_FM_HAS_ETH
        eth_starten(&c);
#endif
    }
    memset(&c, 0, sizeof c);
}

static void taster_task(void *arg)
{
    (void)arg;
    const gpio_num_t pin = (gpio_num_t)CONFIG_FM_BUTTON_GPIO;
    gpio_config_t io = { .pin_bit_mask = 1ULL << pin, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE };
    gpio_config(&io);
    int64_t seit = 0;
    int drei = 0;
    for (;;) {
        int gedrueckt = gpio_get_level(pin) == 0;
        int64_t t = esp_timer_get_time();
        if (gedrueckt) {
            if (!seit) seit = t;
            int64_t d = t - seit;
            if (d >= 20000000) {
                ESP_LOGW(TAG, "Taster 20 s: Werksreset");
                fm_net_werksreset();
            }
            if (d >= 3000000 && !drei) {
                drei = 1;
                ESP_LOGI(TAG, "Taster 3 s: loslassen oeffnet das Einrichtungs-WLAN, bis 20 s halten setzt zurueck");
            }
        } else {
            if (seit && drei && s_stufe != FM_S1) fm_net_ap_oeffnen_fuer(FM_AP_TASTER_SEKUNDEN);
            seit = 0;
            drei = 0;
        }
        if (s_zurueck) {
            s_zurueck = 0;
            betrieb_wiederherstellen();
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

/* ------------------------------------------------------------------ Start */

int fm_net_start(void)
{
    namen();
    s_modus_mux = xSemaphoreCreateRecursiveMutex();
    s_ev = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    esp_err_t e = esp_event_loop_create_default();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) return -1;
    s_ap = esp_netif_create_default_wifi_ap();
    s_sta = esp_netif_create_default_wifi_sta();
    /* Captive Portal (RFC 8910): die Einrichtungsseite per DHCP mitgeben. Der
     * Zeiger muss gueltig bleiben - deshalb static. */
    static const char portal[] = "http://192.168.4.1/";
    esp_netif_dhcps_stop(s_ap);
    esp_netif_dhcps_option(s_ap, ESP_NETIF_OP_SET, ESP_NETIF_CAPTIVEPORTAL_URI, (void *)portal, strlen(portal));
    esp_netif_dhcps_start(s_ap);
    esp_netif_set_hostname(s_sta, s_mdns);
    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&ic));
    esp_wifi_set_storage(WIFI_STORAGE_RAM);   /* WLAN-Bibliothek schreibt nichts ins NVS */
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, ereignis, NULL);
    esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, ereignis, NULL);
#if CONFIG_FM_HAS_ETH
    esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, ereignis, NULL);
#endif
    esp_timer_create_args_t ta = { .callback = ap_zu, .name = "fm_ap" };
    esp_timer_create(&ta, &s_ap_timer);
    esp_timer_create_args_t tr = { .callback = reconnect, .name = "fm_rc" };
    esp_timer_create(&tr, &s_reconnect_timer);
    esp_timer_create_args_t tw = { .callback = waechter, .name = "fm_wache" };
    esp_timer_create(&tw, &s_waechter_timer);
    s_ohne_netz_seit = esp_timer_get_time();
    esp_timer_start_periodic(s_waechter_timer, 30 * 1000000ULL);
    xTaskCreate(taster_task, "fm_taster", 3072, NULL, 5, NULL);

    s_stufe = fm_state_stufe();
    if (s_stufe == FM_S1) {
        s_ap_offen = 1;
        s_ap_bis = 0;
        modus_setzen();
        fm_dns_starten();
        ESP_LOGI(TAG, "Unkonfiguriert: Einrichtungs-WLAN %s offen (Passwort laut Handbuch), http://192.168.4.1/", s_ssid_ap);
        return 0;
    }
    fm_netcfg_t c;
    if (fm_nvs_netz_lesen(&c) != 0) return -1;
    int rc = 0;
    sntp_starten();
    if (!strcmp(c.modus, "wlan")) {
        s_betrieb_wlan = 1;
        s_sta_aktiv = 1;
        modus_setzen();
        sta_setzen(&c);
        esp_wifi_connect();
        ESP_LOGI(TAG, "Betrieb ueber WLAN, Stufe %d", (int)s_stufe);
    } else {
#if CONFIG_FM_HAS_ETH
        rc = eth_starten(&c);
        ESP_LOGI(TAG, "Betrieb ueber LAN (%s), Stufe %d", c.dhcp ? "DHCP" : "feste IP", (int)s_stufe);
#else
        ESP_LOGE(TAG, "LAN eingestellt, diese Hardware hat kein LAN");
        rc = -1;
#endif
    }
    memset(&c, 0, sizeof c);
    return rc;
}

/* --------------------------------------------------------- Verbindungstest */

int fm_net_test(const fm_netcfg_t *c, char *ip, size_t cap, char *fehler, size_t fcap, int timeout_s)
{
    if (ip && cap) ip[0] = 0;
    if (fehler && fcap) fehler[0] = 0;
    if (!c) return -1;
    if (!strcmp(c->modus, "lan")) {
#if CONFIG_FM_HAS_ETH
        xEventGroupClearBits(s_ev, BIT_IP | BIT_FAIL);
        if (eth_starten(c) != 0) {
            snprintf(fehler, fcap, "ungueltig");
            return -1;
        }
        EventBits_t b = xEventGroupWaitBits(s_ev, BIT_IP, pdTRUE, pdFALSE, pdMS_TO_TICKS(timeout_s * 1000));
        if (b & BIT_IP) {
            snprintf(ip, cap, "%s", s_ip);
            s_test_offen = 1;
            return 0;
        }
        snprintf(fehler, fcap, "zeit");
        return -1;
#else
        snprintf(fehler, fcap, "kein_lan");
        return -1;
#endif
    }
    if (strcmp(c->modus, "wlan") || !c->ssid[0]) {
        snprintf(fehler, fcap, "ungueltig");
        return -1;
    }
    s_test = 1;
    trennen_und_warten();
    s_grund = 0;
    s_sta_aktiv = 1;
    modus_setzen();
    sta_setzen(c);
    esp_wifi_connect();
    int64_t ende = esp_timer_get_time() + (int64_t)timeout_s * 1000000;
    int versuche = 0, ok = 0;
    const char *f = "zeit";
    for (;;) {
        int64_t rest = ende - esp_timer_get_time();
        if (rest <= 0) break;
        EventBits_t b = xEventGroupWaitBits(s_ev, BIT_IP | BIT_FAIL, pdTRUE, pdFALSE, pdMS_TO_TICKS(rest / 1000));
        if (b & BIT_IP) { ok = 1; break; }
        if (b & BIT_FAIL) {
            f = grund_text(s_grund);
            if (strcmp(f, "verbindung") || ++versuche > 2) break;
            esp_wifi_connect();
        }
    }
    if (ok) {
        s_test = 0;
        s_test_offen = 1;
        snprintf(ip, cap, "%s", s_ip);
        return 0;
    }
    /* Gescheitert: zurueck auf das gespeicherte Netz. Ohne das verbaende sich
     * ein Gateway im Betrieb mit den Testdaten neu - bei falschem Passwort
     * bis zum naechsten Neustart ohne Netz. */
    trennen_und_warten();
    s_sta_aktiv = s_betrieb_wlan;
    modus_setzen();
    if (s_betrieb_wlan) {
        fm_netcfg_t b;
        if (fm_nvs_netz_lesen(&b) == 0 && !strcmp(b.modus, "wlan")) sta_setzen(&b);
        memset(&b, 0, sizeof b);
        s_test = 0;
        esp_wifi_connect();
    }
    s_test = 0;
    snprintf(fehler, fcap, "%s", f);
    return -1;
}

/* ------------------------------------------------------- Einrichtungs-WLAN */

void fm_net_ap_oeffnen_fuer(int sekunden)
{
    s_ap_offen = 1;
    s_ap_bis = esp_timer_get_time() + (int64_t)sekunden * 1000000;
    modus_setzen();
    esp_timer_stop(s_ap_timer);
    esp_timer_start_once(s_ap_timer, (uint64_t)sekunden * 1000000ULL);
    fm_dns_starten();
    ESP_LOGI(TAG, "Einrichtungs-WLAN %s fuer %d s offen", s_ssid_ap, sekunden);
}

int fm_net_ap_offen(void) { return s_ap_offen; }

int fm_net_ap_rest_s(void)
{
    if (!s_ap_offen) return 0;
    if (!s_ap_bis) return -1;
    int64_t r = (s_ap_bis - esp_timer_get_time()) / 1000000;
    return r > 0 ? (int)r : 0;
}

int fm_net_hat_netz(void) { return s_netz; }

int fm_net_ip(char *out, size_t cap)
{
    if (!s_netz || !s_ip[0]) return -1;
    snprintf(out, cap, "%s", s_ip);
    return 0;
}

int fm_net_ist_wlan(void)
{
    return s_betrieb_wlan ? 1 : 0;
}

int fm_net_rssi(int *dbm)
{
    wifi_ap_record_t r;
    if (!s_betrieb_wlan || esp_wifi_sta_get_ap_info(&r) != ESP_OK) return -1;
    *dbm = r.rssi;
    return 0;
}

int fm_net_scan(cJSON *liste)
{
    /* Scannen braucht den Client-Teil: bei offenem Einrichtungs-WLAN laeuft er
     * ohnehin (APSTA), sonst kurz zuschalten. */
    int vorher = s_sta_aktiv || s_ap_offen;
    if (!vorher) {
        s_sta_aktiv = 1;
        modus_setzen();
    }
    wifi_scan_config_t sc;
    memset(&sc, 0, sizeof sc);
    esp_err_t e = esp_wifi_scan_start(&sc, true);
    uint16_t n = 24;
    wifi_ap_record_t *r = malloc(n * sizeof *r);
    if (!r) e = ESP_ERR_NO_MEM;
    if (e == ESP_OK && esp_wifi_scan_get_ap_records(&n, r) != ESP_OK) n = 0;
    for (uint16_t i = 0; e == ESP_OK && i < n; i++) {
        const char *ssid = (const char *)r[i].ssid;
        if (!ssid[0]) continue;
        int doppelt = 0;
        const cJSON *x;
        cJSON_ArrayForEach(x, liste) {
            const cJSON *s = cJSON_GetObjectItemCaseSensitive(x, "ssid");
            if (cJSON_IsString(s) && !strcmp(s->valuestring, ssid)) { doppelt = 1; break; }
        }
        if (doppelt) continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "ssid", ssid);
        cJSON_AddNumberToObject(o, "rssi", r[i].rssi);
        cJSON_AddBoolToObject(o, "offen", r[i].authmode == WIFI_AUTH_OPEN);
        cJSON_AddItemToArray(liste, o);
    }
    free(r);
    if (!vorher) {
        s_sta_aktiv = 0;
        modus_setzen();
    }
    return e == ESP_OK ? 0 : -1;
}

const char *fm_net_ap_ssid(void) { return s_ssid_ap; }
const char *fm_net_mdns_name(void) { return s_mdns; }

void fm_net_werksreset(void)
{
    fm_nvs_alles_loeschen();
    esp_restart();
}
