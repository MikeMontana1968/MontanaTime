/*
 * Settings: one versioned blob in NVS. Kconfig values are the first-boot defaults.
 */
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "sdkconfig.h"

#include "app.h"

#define SETTINGS_VERSION 1
#define NVS_NAMESPACE "montanatime"
#define NVS_KEY "settings"

static const char *TAG = "settings";

mt_settings_t g_set;

static void set_defaults(void)
{
    memset(&g_set, 0, sizeof(g_set));
    g_set.version = SETTINGS_VERSION;
    strlcpy(g_set.ssid, CONFIG_MT_WIFI_SSID, sizeof(g_set.ssid));
    strlcpy(g_set.password, CONFIG_MT_WIFI_PASSWORD, sizeof(g_set.password));
    g_set.lat = strtod(CONFIG_MT_LATITUDE, NULL);
    g_set.lon = strtod(CONFIG_MT_LONGITUDE, NULL);
    strlcpy(g_set.tz, CONFIG_MT_TIMEZONE, sizeof(g_set.tz));
#ifdef CONFIG_MT_FAHRENHEIT
    g_set.fahrenheit = true;
#endif
    g_set.alarm_on = false;
    g_set.alarm_hour = 7;
    g_set.alarm_min = 0;
    g_set.snooze_min = 9;
    g_set.volume = 70;
    strlcpy(g_set.alarm_file, CONFIG_MT_ALARM_FILE, sizeof(g_set.alarm_file));
}

void settings_load(void)
{
    set_defaults();

    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGI(TAG, "No stored settings, using build defaults");
        return;
    }
    mt_settings_t stored;
    size_t len = sizeof(stored);
    esp_err_t err = nvs_get_blob(h, NVS_KEY, &stored, &len);
    nvs_close(h);

    if (err == ESP_OK && len == sizeof(stored) && stored.version == SETTINGS_VERSION) {
        g_set = stored;
        ESP_LOGI(TAG, "Loaded settings (lat %.4f, lon %.4f, tz %s)", g_set.lat, g_set.lon, g_set.tz);
    } else {
        ESP_LOGW(TAG, "Stored settings missing or from another version, using build defaults");
    }
}

void settings_save(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_blob(h, NVS_KEY, &g_set, sizeof(g_set));
        if (err == ESP_OK) {
            err = nvs_commit(h);
        }
        nvs_close(h);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Saving settings failed: %s", esp_err_to_name(err));
    }
}
