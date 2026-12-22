/*
 * Host test for the brightness logic.
 *   gcc -O2 -Wall -DMT_HOST_TEST -I ../main brightness_test.c ../main/brightness.c ../main/almanac.c -lm -o brightness_test
 */
#include <stdio.h>

#include "app.h"

static int fails;

static void check(const char *what, int got, int want)
{
    printf("%-44s got %4d  want %4d  %s\n", what, got, want, got == want ? "ok" : "FAIL");
    if (got != want) {
        fails++;
    }
}

int main(void)
{
    check("sun well below horizon", mt_brightness_for_sun(-30, 10, 100), 10);
    check("sun at -6 (end of civil twilight)", mt_brightness_for_sun(-6, 10, 100), 10);
    check("sun on the horizon", mt_brightness_for_sun(0, 10, 100), 55);
    check("sun at +6", mt_brightness_for_sun(6, 10, 100), 100);
    check("sun high", mt_brightness_for_sun(40, 10, 100), 100);
    check("sun at -3", mt_brightness_for_sun(-3, 10, 100), 33);

    check("step up, slow", mt_brightness_step(10, 100, 1), 11);
    check("step up, fast", mt_brightness_step(10, 100, 10), 20);
    check("step up does not overshoot", mt_brightness_step(95, 100, 10), 100);
    check("step down", mt_brightness_step(100, 10, 1), 99);
    check("step down does not overshoot", mt_brightness_step(12, 10, 10), 10);
    check("at target", mt_brightness_step(40, 40, 10), 40);

    /* Alarm at night: slow ramp from 10 to 100 takes 90 ticks of 50 ms = 4.5 s. */
    int level = 10, ticks = 0;
    while (level != 100) {
        level = mt_brightness_step(level, 100, 1);
        ticks++;
    }
    check("alarm ramp length in ticks", ticks, 90);

    /* Real sun at Helena on the winter solstice (UTC times). */
    double lat = 46.5891, lon = -112.0391;
    check("Helena 2026-12-21 19:30 UTC (midday)", mt_brightness_for_sun(alm_sun_altitude(1797881400, lat, lon), 10, 100), 100);
    check("Helena 2026-12-22 07:00 UTC (midnight)", mt_brightness_for_sun(alm_sun_altitude(1797922800, lat, lon), 10, 100), 10);

    printf(fails ? "\n%d check(s) FAILED\n" : "\nAll checks passed\n", fails);
    return fails != 0;
}
