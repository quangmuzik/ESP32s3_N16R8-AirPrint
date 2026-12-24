#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"

static const char *TAG = "WIFI_FO";

#define MAX_RETRY_PRIMARY 3
#define SCAN_INTERVAL_MS  (5 * 60 * 1000) // Quét lại mạng chính mỗi 5 phút

typedef struct {
    char ssid1[33];
    char pass1[65];
    char ssid2[33];
    char pass2[65];
} wifi_dual_cfg_t;

static wifi_dual_cfg_t s_cfg;
static int s_retry_count = 0;
static bool s_using_backup = false;
static bool s_connected = false;
volatile bool g_printer_is_busy = false;

static void apply_wifi_config(const char *ssid, const char *pass) {
    wifi_config_t wc = {0};
    strncpy((char *)wc.sta.ssid, ssid, sizeof(wc.sta.ssid) - 1);
    strncpy((char *)wc.sta.password, pass, sizeof(wc.sta.password) - 1);
    wc.sta.threshold.authmode = strlen(pass) > 0 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    esp_wifi_connect();
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        s_using_backup = false;
        apply_wifi_config(s_cfg.ssid1, s_cfg.pass1);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_connected = false;
        if (!s_using_backup) {
            if (s_retry_count < MAX_RETRY_PRIMARY) {
                s_retry_count++;
                ESP_LOGW(TAG, "Mat ket noi Wi-Fi chinh, thu lai %d/%d", s_retry_count, MAX_RETRY_PRIMARY);
                esp_wifi_connect();
            } else if (strlen(s_cfg.ssid2) > 0) {
                ESP_LOGW(TAG, "Chuyen sang Wi-Fi du phong: %s", s_cfg.ssid2);
                s_using_backup = true;
                s_retry_count = 0;
                apply_wifi_config(s_cfg.ssid2, s_cfg.pass2);
            } else {
                esp_wifi_connect();
            }
        } else {
            ESP_LOGW(TAG, "Mat ket noi Wi-Fi du phong, thu lai mang chinh...");
            s_using_backup = false;
            s_retry_count = 0;
            apply_wifi_config(s_cfg.ssid1, s_cfg.pass1);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
        s_connected = true;
        s_retry_count = 0;
        ESP_LOGI(TAG, "Da ket noi (%s) - IP: " IPSTR,
                 s_using_backup ? "BACKUP" : "PRIMARY", IP2STR(&event->ip_info.ip));
    }
}

static void wifi_failback_task(void *pv) {
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(SCAN_INTERVAL_MS));
        if (s_using_backup && s_connected && !g_printer_is_busy) {
            wifi_scan_config_t scan_cfg = {
                .ssid = (uint8_t *)s_cfg.ssid1,
                .show_hidden = true
            };
            if (esp_wifi_scan_start(&scan_cfg, true) == ESP_OK) {
                uint16_t ap_num = 0;
                esp_wifi_scan_get_ap_num(&ap_num);
                if (ap_num > 0) {
                    ESP_LOGI(TAG, "Phat hien mang chinh '%s' co song -> Quay ve!", s_cfg.ssid1);
                    s_using_backup = false;
                    s_retry_count = 0;
                    esp_wifi_disconnect();
                    apply_wifi_config(s_cfg.ssid1, s_cfg.pass1);
                }
            }
        }
    }
}

void wifi_failover_start(const char *ssid1, const char *pass1, const char *ssid2, const char *pass2) {
    strncpy(s_cfg.ssid1, ssid1, 32);
    strncpy(s_cfg.pass1, pass1, 64);
    strncpy(s_cfg.ssid2, ssid2 ? ssid2 : "", 32);
    strncpy(s_cfg.pass2, pass2 ? pass2 : "", 64);

    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_start();

    xTaskCreate(wifi_failback_task, "wifi_fb", 3072, NULL, 2, NULL);
}
