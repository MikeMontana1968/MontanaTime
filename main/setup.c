/*
 * MontanaTime: setup mode. Plugging in a USB keyboard (or pressing a key on
 * one already plugged in) opens the setup screen; Enter on the last field
 * joins the Wi-Fi network, looks up the zip code and saves; Esc or unplugging
 * the keyboard leaves without saving.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

#include "app.h"

static const char *TAG = "setup";

#define WIFI_JOIN_TIMEOUT_MS 25000

typedef struct {
    char ssid[33];
    char password[65];
    char zip[6];
} setup_form_t;

static volatile bool s_busy; /* the apply task is running: keys are ignored */
static uint32_t s_seen_plugs;

/* Status line updates from the apply task, which is not the LVGL task. */
static void status(const char *msg, int kind)
{
    bsp_display_lock(-1);
    setup_ui_status(msg, kind);
    bsp_display_unlock();
}

static void apply_task(void *arg)
{
    setup_form_t *f = arg;
    char msg[96];
    bool ok = false;

    /* 1. Wi-Fi: join if anything changed, or if we are not connected. */
    bool wifi_changed = strcmp(f->ssid, g_set.ssid) != 0 || strcmp(f->password, g_set.password) != 0;
    if (wifi_changed || !net_is_connected()) {
        snprintf(msg, sizeof(msg), "Joining\n%s", f->ssid);
        status(msg, MT_STATUS_INFO);
        net_set_wifi(f->ssid, f->password);
        if (!net_wait_connected(WIFI_JOIN_TIMEOUT_MS)) {
            status("Could not join Wi-Fi.\nCheck name and password.", MT_STATUS_ERROR);
            if (wifi_changed && g_set.ssid[0]) {
                net_set_wifi(g_set.ssid, g_set.password); /* back to the network that was saved */
            }
            goto out;
        }
        if (wifi_changed) {
            strlcpy(g_set.ssid, f->ssid, sizeof(g_set.ssid));
            strlcpy(g_set.password, f->password, sizeof(g_set.password));
            settings_save(); /* keep working Wi-Fi even if the zip lookup fails */
        }
    }

    /* 2. Zip code: look it up only when it changed. */
    if (strcmp(f->zip, g_set.zip) != 0) {
        snprintf(msg, sizeof(msg), "Looking up\n%s", f->zip);
        status(msg, MT_STATUS_INFO);
        mt_geo_t geo;
        int r = geo_lookup_zip(f->zip, &geo);
        if (r == MT_GEO_ERROR) {
            status("Lookup failed.\nPress Enter to retry.", MT_STATUS_ERROR);
            goto out;
        }
        if (r != MT_GEO_OK) {
            snprintf(msg, sizeof(msg), "Zip %s not found.\nTry a neighbouring zip.", f->zip);
            status(msg, MT_STATUS_ERROR);
            goto out;
        }
        g_set.lat = geo.lat;
        g_set.lon = geo.lon;
        strlcpy(g_set.tz, geo.tz, sizeof(g_set.tz));
        strlcpy(g_set.zip, f->zip, sizeof(g_set.zip));
        strlcpy(g_set.place, geo.place, sizeof(g_set.place));
        settings_save();
        setenv("TZ", g_set.tz, 1);
        tzset();
        app_refresh_now(); /* new sun, moon and weather for the new place */
    }
    ok = true;
    ESP_LOGI(TAG, "Setup saved");

out:
    if (ok) {
        bsp_display_lock(-1);
        setup_ui_close();
        bsp_display_unlock();
    }
    free(f);
    s_busy = false;
    vTaskDelete(NULL);
}

static void submit(void)
{
    setup_form_t *f = calloc(1, sizeof(*f));
    if (!f) {
        return;
    }
    setup_ui_get(f->ssid, sizeof(f->ssid), f->password, sizeof(f->password), f->zip, sizeof(f->zip));
    if (f->ssid[0] == '\0') {
        setup_ui_status("Enter the Wi-Fi name.", MT_STATUS_ERROR);
    } else if (!mt_geo_zip_ok(f->zip)) {
        setup_ui_status("Enter a 5-digit zip code.", MT_STATUS_ERROR);
    } else {
        s_busy = true;
        if (xTaskCreate(apply_task, "mt_setup", 8192, f, 4, NULL) == pdPASS) {
            return; /* the task owns f now */
        }
        s_busy = false;
    }
    free(f);
}

static void open_screen(void)
{
    setup_ui_open(g_set.ssid, g_set.password, g_set.zip, g_set.place);
}

/* Runs in the LVGL task, so it may touch the screen directly. */
static void poll_cb(lv_timer_t *t)
{
    uint32_t plugs = usb_kbd_plug_count();
    if (plugs != s_seen_plugs) {
        s_seen_plugs = plugs;
        open_screen();
    }
    if (setup_ui_is_open() && !usb_kbd_present() && !s_busy) {
        setup_ui_close(); /* keyboard unplugged: back to the clock, nothing saved */
        return;
    }

    for (int key; (key = usb_kbd_read()) != 0;) {
        lv_display_trigger_activity(NULL); /* typing keeps the backlight at full, like a touch */
        if (s_busy) {
            continue;
        }
        if (!setup_ui_is_open()) {
            open_screen(); /* any key brings setup back while the keyboard stays plugged in */
            continue;
        }
        int action = setup_ui_key(key);
        if (action == MT_SETUP_CANCEL) {
            setup_ui_close();
        } else if (action == MT_SETUP_SUBMIT) {
            submit();
        }
    }
}

void setup_init(void)
{
    lv_timer_create(poll_cb, 30, NULL);
}
