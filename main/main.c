/*
 * MontanaTime: 24-hour almanac clock for the Waveshare ESP32-P4-WIFI6-Touch-LCD-3.4C.
 */
#include <stdlib.h>
#include <string.h>

#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "app.h"

static const char *TAG = "main";

#define WEATHER_PERIOD_S (30 * 60)
#define WEATHER_RETRY_S 60

mt_model_t g_model;
static SemaphoreHandle_t s_model_mutex;

void model_lock(void)
{
    xSemaphoreTake(s_model_mutex, portMAX_DELAY);
}

void model_unlock(void)
{
    xSemaphoreGive(s_model_mutex);
}

bool time_is_valid(void)
{
    return time(NULL) > 1700000000; /* anything after Nov 2023 means the clock has been set */
}

static void update_almanac(time_t now)
{
    alm_span_t sun[MT_MAX_SPANS], moon[MT_MAX_SPANS];
    int n_sun = alm_sun_spans(now, g_set.lat, g_set.lon, sun, MT_MAX_SPANS);
    int n_moon = alm_moon_spans(now, g_set.lat, g_set.lon, moon, MT_MAX_SPANS);
    static float sun_alt[MT_SUN_SAMPLES];
    alm_sun_altitudes(now, MT_SUN_STEP_S, MT_SUN_SAMPLES, g_set.lat, g_set.lon, sun_alt);
    double phase;
    float illum = (float)alm_moon_illumination(now, &phase);

    model_lock();
    memcpy(g_model.sun, sun, sizeof(sun));
    g_model.n_sun = n_sun;
    g_model.sun_from = now;
    memcpy(g_model.sun_alt, sun_alt, sizeof(sun_alt));
    memcpy(g_model.moon, moon, sizeof(moon));
    g_model.n_moon = n_moon;
    g_model.moon_illum = illum;
    g_model.moon_phase = (float)phase;
    g_model.revision++;
    model_unlock();
}

static bool update_weather(void)
{
    static mt_wx_hour_t wx[MT_WX_HOURS];
    int n = weather_fetch(wx, MT_WX_HOURS);
    if (n <= 0) {
        return false;
    }
    model_lock();
    memcpy(g_model.wx, wx, sizeof(wx[0]) * n);
    g_model.n_wx = n;
    g_model.revision++;
    model_unlock();
    return true;
}

static volatile bool s_refresh_now;

void app_refresh_now(void)
{
    s_refresh_now = true;
}

static void worker_task(void *arg)
{
    time_t last_almanac_min = -1;
    time_t next_weather = 0;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        if (!time_is_valid()) {
            continue;
        }
        time_t now = time(NULL);

        if (s_refresh_now) {
            s_refresh_now = false;
            last_almanac_min = -1;
            next_weather = 0;
        }

        /* The dial is a rolling "next 24 hours", so refresh the spans every minute. */
        if (now / 60 != last_almanac_min) {
            last_almanac_min = now / 60;
            update_almanac(now);
        }

        if (now >= next_weather && net_is_connected()) {
            bool ok = update_weather();
            next_weather = time(NULL) + (ok ? WEATHER_PERIOD_S : WEATHER_RETRY_S);
        }

        alarm_tick(now);
    }
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    s_model_mutex = xSemaphoreCreateMutex();
    settings_load();
    setenv("TZ", g_set.tz, 1);
    tzset();

    /* Display + touch + LVGL, configured as in Waveshare's LVGL 9 example for this board. */
    bsp_display_cfg_t cfg = {
        .lv_adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG(),
        .rotation = ESP_LV_ADAPTER_ROTATE_0,
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_TRIPLE_PARTIAL,
    };
    bsp_display_start_with_config(&cfg);
    bsp_display_backlight_on();

    bsp_display_lock(-1);
    face_create();
    brightness_init();
    setup_init();
    bsp_display_unlock();

    alarm_init();
    net_start();
    usb_kbd_start();

    xTaskCreate(worker_task, "mt_worker", 8192, NULL, 4, NULL);
    ESP_LOGI(TAG, "MontanaTime running");
}
