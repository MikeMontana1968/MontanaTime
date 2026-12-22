/*
 * MontanaTime: backlight brightness.
 *
 * The level wanted at any moment is the highest of three things:
 *   - the sun: night level while the sun is below civil twilight, day level
 *     once it is a few degrees up, a straight line between the two;
 *   - touch: full brightness for a few seconds after the screen is touched;
 *   - the alarm: full brightness while it rings.
 * The backlight then moves towards that level a step at a time: quickly for a
 * touch, slowly for everything else (so the alarm ramps up and the screen
 * fades back down afterwards).
 *
 * The two functions at the top are plain C so they can be tested on a PC
 * (test/brightness_test.c); the rest needs the board.
 */
#include "app.h"

#define SUN_NIGHT_DEG (-6.0) /* at or below: night level (end of civil twilight) */
#define SUN_DAY_DEG 6.0      /* at or above: day level */

#define TICK_MS 50
#define STEP_SLOW 1  /* percent per tick: about 4.5 s from 10 % to 100 % */
#define STEP_FAST 10 /* percent per tick: under half a second */

int mt_brightness_for_sun(double alt_deg, int night_pct, int day_pct)
{
    if (alt_deg <= SUN_NIGHT_DEG) {
        return night_pct;
    }
    if (alt_deg >= SUN_DAY_DEG) {
        return day_pct;
    }
    double f = (alt_deg - SUN_NIGHT_DEG) / (SUN_DAY_DEG - SUN_NIGHT_DEG);
    return night_pct + (int)((day_pct - night_pct) * f + 0.5);
}

int mt_brightness_step(int current, int target, int step)
{
    if (current < target) {
        return current + step < target ? current + step : target;
    }
    if (current > target) {
        return current - step > target ? current - step : target;
    }
    return current;
}

#ifndef MT_HOST_TEST

#include "bsp/esp-bsp.h"
#include "lvgl.h"
#include "sdkconfig.h"

#define SUN_REFRESH_MS 30000

static int s_level = 100; /* what the backlight is set to now */
static int s_sun_level = 100;
static uint32_t s_sun_checked;
static bool s_sun_known;

static void tick_cb(lv_timer_t *t)
{
    uint32_t ms = lv_tick_get();
    if (!s_sun_known || ms - s_sun_checked >= SUN_REFRESH_MS) {
        s_sun_checked = ms;
        if (time_is_valid()) {
            double alt = alm_sun_altitude(time(NULL), g_set.lat, g_set.lon);
            s_sun_level = mt_brightness_for_sun(alt, CONFIG_MT_BRIGHT_NIGHT, CONFIG_MT_BRIGHT_DAY);
            s_sun_known = true;
        } else {
            s_sun_level = CONFIG_MT_BRIGHT_DAY; /* no clock yet, so no idea where the sun is */
        }
    }

    bool touched = lv_display_get_inactive_time(NULL) < CONFIG_MT_BRIGHT_TOUCH_S * 1000u;
    int target = s_sun_level;
    if (touched || alarm_is_ringing()) {
        target = 100;
    }

    int next = mt_brightness_step(s_level, target, touched ? STEP_FAST : STEP_SLOW);
    if (next != s_level) {
        s_level = next;
        bsp_display_brightness_set(s_level);
    }
}

void brightness_init(void)
{
    bsp_display_brightness_set(s_level);
    lv_timer_create(tick_cb, TICK_MS, NULL);
}

#endif /* MT_HOST_TEST */
