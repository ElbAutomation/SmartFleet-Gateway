/* Captive Portal im Einrichtungs-WLAN: ein winziger DNS-Server beantwortet jede
 * A-Anfrage mit 192.168.4.1. Die Pruefanfrage des Handys nach dem Verbinden
 * (Android connectivitycheck.gstatic.com, iOS captive.apple.com, Windows
 * msftconnecttest.com) landet so beim Geraet, der Webserver leitet auf die
 * Einrichtungsseite weiter, und das Handy oeffnet sie von selbst.
 *
 * Gebunden nur an die Adresse des Einrichtungs-WLANs - im Kundennetz antwortet
 * er nicht. Der Task beendet sich, sobald das Einrichtungs-WLAN zu ist. */
#include "fm_net.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "esp_log.h"

static const char *TAG = "fm_dns";
static volatile int s_laeuft;
/* Start und Ende des Tasks unter einer Sperre: Wurde das Einrichtungs-WLAN
 * geschlossen und binnen der 2-s-Leserunde wieder geoeffnet, sah
 * fm_dns_starten() den alten Task noch laufen, der sich danach beendete -
 * ohne DNS (Review P1a). Jetzt prueft der Task beim Ende erneut. */
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

#define AP_IP_BYTES 192, 168, 4, 1

static void dns_task(void *arg)
{
    (void)arg;
    int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(53) };
    a.sin_addr.s_addr = htonl((192u << 24) | (168u << 16) | (4u << 8) | 1u);
    struct timeval tv = { .tv_sec = 2 };
    /* Die AP-Schnittstelle steht direkt nach dem Start evtl. noch nicht - einige Versuche. */
    int gebunden = 0;
    for (int v = 0; s >= 0 && v < 20 && !gebunden; v++) {
        gebunden = bind(s, (struct sockaddr *)&a, sizeof a) == 0;
        if (!gebunden) vTaskDelay(pdMS_TO_TICKS(500));
    }
    if (s < 0 || !gebunden) {
        ESP_LOGW(TAG, "DNS fuer das Captive Portal nicht gestartet");
        if (s >= 0) close(s);
        s_laeuft = 0;
        vTaskDelete(NULL);
        return;
    }
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    ESP_LOGI(TAG, "Captive Portal: DNS antwortet mit 192.168.4.1");
    uint8_t buf[512];
    for (;;) {
    while (fm_net_ap_offen()) {
        struct sockaddr_in von;
        socklen_t vl = sizeof von;
        int n = recvfrom(s, buf, sizeof buf - 16, 0, (struct sockaddr *)&von, &vl);
        if (n < 12) continue;
        /* Nur Standardanfragen (QR=0, OPCODE=0) mit genau einer Frage */
        if ((buf[2] & 0xF8) != 0 || buf[4] != 0 || buf[5] != 1) continue;
        int p = 12;
        while (p < n && buf[p]) p += buf[p] + 1;          /* Name ueberspringen */
        if (p + 5 > n) continue;
        uint16_t typ = (uint16_t)(buf[p + 1] << 8 | buf[p + 2]);
        int ende = p + 5;                                  /* Ende der Frage */
        buf[2] = 0x84 | (buf[2] & 0x01);                   /* Antwort, autoritativ, RD uebernehmen */
        buf[3] = 0x00;                                     /* RA=0, RCODE=0 */
        buf[6] = 0; buf[8] = 0; buf[9] = 0; buf[10] = 0; buf[11] = 0;
        int len = ende;
        if (typ == 1) {                                    /* A: auf uns zeigen */
            buf[7] = 1;
            const uint8_t ans[] = { 0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0x3C, 0x00, 0x04, AP_IP_BYTES };
            memcpy(buf + ende, ans, sizeof ans);
            len += sizeof ans;
        } else {
            buf[7] = 0;                                    /* AAAA und Rest: keine Antwortsaetze */
        }
        sendto(s, buf, len, 0, (struct sockaddr *)&von, vl);
    }
        taskENTER_CRITICAL(&s_mux);
        int weiter = fm_net_ap_offen();   /* inzwischen wieder geoeffnet: weitermachen */
        if (!weiter) s_laeuft = 0;
        taskEXIT_CRITICAL(&s_mux);
        if (!weiter) break;
    }
    close(s);
    ESP_LOGI(TAG, "Captive Portal: DNS beendet");
    vTaskDelete(NULL);
}

void fm_dns_starten(void)
{
    taskENTER_CRITICAL(&s_mux);
    int starten = !s_laeuft;
    s_laeuft = 1;
    taskEXIT_CRITICAL(&s_mux);
    if (starten && xTaskCreate(dns_task, "fm_dns", 3072, NULL, 4, NULL) != pdPASS) s_laeuft = 0;
}
