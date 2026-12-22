/*
 * Wi-Fi station (through the ESP32-C6 via esp_hosted / esp_wifi_remote) and SNTP.
 */
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "sdkconfig.h"

#include "app.h"

static const char *TAG = "net";

static volatile bool s_connected;
static bool s_started;
static TimerHandle_t s_retry_timer;

bool net_is_connected(void)
{
    return s_connected;
}

static void set_wifi_flag(bool up)
{
    s_connected = up;
    model_lock();
    g_model.wifi_up = up;
    g_model.revision++;
    model_unlock();
}

static void retry_cb(TimerHandle_t t)
{
    esp_wifi_connect();
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_connected) {
            ESP_LOGW(TAG, "Wi-Fi lost, reconnecting");
        }
        set_wifi_flag(false);
        /* Retry forever, 5 s apart, without blocking the event task. */
        xTimerStart(s_retry_timer, 0);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = data;
        ESP_LOGI(TAG, "Connected, IP " IPSTR, IP2STR(&ev->ip_info.ip));
        set_wifi_flag(true);
    }
}

void net_start(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    s_retry_timer = xTimerCreate("wifi_retry", pdMS_TO_TICKS(5000), pdFALSE, NULL, retry_cb);

    /* SNTP starts itself as soon as the interface gets an address. */
    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG(CONFIG_MT_NTP_SERVER);
    esp_netif_sntp_init(&sntp);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL, NULL));

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));

    if (g_set.ssid[0] == '\0') {
        ESP_LOGW(TAG, "No Wi-Fi configured yet: plug in a USB keyboard to set it up");
        return;
    }
    net_set_wifi(g_set.ssid, g_set.password);
}

void net_set_wifi(const char *ssid, const char *password)
{
    wifi_config_t wc = { 0 };
    strlcpy((char *)wc.sta.ssid, ssid, sizeof(wc.sta.ssid));
    strlcpy((char *)wc.sta.password, password, sizeof(wc.sta.password));

    ESP_LOGI(TAG, "Connecting to \"%s\"", ssid);
    if (!s_started) {
        esp_wifi_set_config(WIFI_IF_STA, &wc);
        s_started = esp_wifi_start() == ESP_OK; /* the start event triggers the first connect */
        return;
    }
    xTimerStop(s_retry_timer, 0);
    esp_wifi_disconnect(); /* the disconnect event restarts the retry timer */
    set_wifi_flag(false);
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    esp_wifi_connect();
}

bool net_wait_connected(int timeout_ms)
{
    for (int waited = 0; waited < timeout_ms && !s_connected; waited += 100) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return s_connected;
}
