/*
 * PC preview of the MontanaTime clock face.
 * Renders face.c with the real LVGL software renderer into a raw 800x800 BGRA
 * file; build_sim.py compiles this and converts the frame to a PNG.
 * Weather here is made up; sun and moon come from the real almanac code.
 * With "setup" as a second argument it shows the keyboard setup screen instead.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

#include "lvgl.h"

#include "app.h"

#define W 800
#define H 800

mt_settings_t g_set;
mt_model_t g_model;

void model_lock(void) {}
void model_unlock(void) {}
bool time_is_valid(void) { return true; }
void alarm_open_editor(void) {}
void alarm_set(int hour, int min) {}
void alarm_set_enabled(bool on) {}

static uint32_t s_fb[W * H];
static uint8_t s_draw_buf[W * H * 4];
static uint32_t s_ms;

static uint32_t tick_cb(void)
{
    return s_ms;
}

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    int w = a->x2 - a->x1 + 1;
    for (int y = a->y1; y <= a->y2; y++) {
        memcpy(&s_fb[y * W + a->x1], px, (size_t)w * 4);
        px += w * 4;
    }
    lv_display_flush_ready(d);
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "face.bgra";

    putenv("TZ=MST7MDT");
    tzset();

    g_set.lat = 46.5891; /* Helena, Montana */
    g_set.lon = -112.0391;
    g_set.fahrenheit = true;
    g_set.alarm_on = true;
    g_set.alarm_hour = 7;
    g_set.alarm_min = 0;

    time_t now = time(NULL);
    g_model.n_sun = alm_sun_spans(now, g_set.lat, g_set.lon, g_model.sun, MT_MAX_SPANS);
    g_model.n_moon = alm_moon_spans(now, g_set.lat, g_set.lon, g_model.moon, MT_MAX_SPANS);
    g_model.sun_from = now;
    alm_sun_altitudes(now, MT_SUN_STEP_S, MT_SUN_SAMPLES, g_set.lat, g_set.lon, g_model.sun_alt);
    double phase;
    g_model.moon_illum = (float)alm_moon_illumination(now, &phase);
    g_model.moon_phase = (float)phase;
    g_model.wifi_up = true;
    g_model.revision = 1;

    static const uint8_t codes[8] = { 0, 2, 3, 71, 63, 95, 45, 1 }; /* one of each icon */
    g_model.n_wx = MT_WX_HOURS;
    for (int i = 0; i < MT_WX_HOURS; i++) {
        time_t t = now / 3600 * 3600 + i * 3600;
        g_model.wx[i].t = t;
        g_model.wx[i].code = codes[(t / 3600 / 3) % 8];
        g_model.wx[i].temp = 24.0f - 9.0f * (float)((i + 6) % 24 > 12 ? 24 - (i + 6) % 24 : (i + 6) % 24) / 6.0f + 6;
        g_model.wx[i].is_day = alm_sun_altitude(t + 1800, g_set.lat, g_set.lon) > 0;
    }

    lv_init();
    lv_tick_set_cb(tick_cb);
    lv_display_t *disp = lv_display_create(W, H);
    lv_display_set_buffers(disp, s_draw_buf, NULL, sizeof(s_draw_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, flush_cb);

    face_create();

    /* "setup" as the second argument: show the keyboard setup screen, mid-entry. */
    if (argc > 2 && strcmp(argv[2], "setup") == 0) {
        setup_ui_open("Bobcat-2G", "trout&elk-1889", "", "");
        for (const char *p = "5960"; *p; p++) {
            setup_ui_key(*p);
        }
    }

    /* Land in the first half of a second so the blinking seconds dot is lit. */
    struct timeval tv;
    gettimeofday(&tv, NULL);
    if (tv.tv_usec > 300000) {
        usleep(1050000 - tv.tv_usec);
    }
    for (int i = 0; i < 10; i++) {
        s_ms += 300;
        lv_timer_handler();
    }

    FILE *f = fopen(out, "wb");
    if (!f) {
        perror(out);
        return 1;
    }
    fwrite(s_fb, sizeof(s_fb), 1, f);
    fclose(f);
    printf("wrote %s\n", out);
    return 0;
}
