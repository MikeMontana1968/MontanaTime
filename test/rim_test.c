/*
 * Host test for the rim touch -> alarm time mapping.
 *   gcc -O2 -Wall -I ../main rim_test.c ../main/rim.c -lm -o rim_test
 */
#include <math.h>
#include <stdio.h>

#include "app.h"

static int fails;

/* Touch at a clock time (hours, 24 h) and radius; expect want_h:want_m, or a miss if want_h < 0. */
static void at(const char *what, double clock_hours, double radius, int want_h, int want_m)
{
    double a = (clock_hours - 12.0) * 15.0 * 3.14159265358979323846 / 180.0;
    int dx = (int)lround(radius * sin(a)), dy = (int)lround(-radius * cos(a));
    int h = -1, m = -1;
    bool hit = mt_rim_to_alarm(dx, dy, &h, &m);
    bool ok = want_h < 0 ? !hit : (hit && h == want_h && m == want_m);
    if (hit) {
        printf("%-44s %02d:%02d   %s\n", what, h, m, ok ? "ok" : "FAIL");
    } else {
        printf("%-44s miss    %s\n", what, ok ? "ok" : "FAIL");
    }
    fails += !ok;
}

int main(void)
{
    at("top of the dial", 12.0, 380, 12, 0);
    at("right (18:00)", 18.0, 380, 18, 0);
    at("bottom (midnight)", 0.0, 380, 0, 0);
    at("just before midnight, 23:50", 23.0 + 50 / 60.0, 380, 0, 0);
    at("left (06:00)", 6.0, 380, 6, 0);
    at("07:00 exactly", 7.0, 364, 7, 0);
    at("07:10 rounds down to 07:00", 7.0 + 10 / 60.0, 364, 7, 0);
    at("07:20 rounds up to 07:30", 7.0 + 20 / 60.0, 364, 7, 30);
    at("07:30 exactly", 7.5, 364, 7, 30);
    at("07:40 rounds down to 07:30", 7.0 + 40 / 60.0, 364, 7, 30);
    at("07:50 rounds up to 08:00", 7.0 + 50 / 60.0, 364, 8, 0);
    at("22:30", 22.5, 390, 22, 30);
    at("00:30", 0.5, 390, 0, 30);
    at("inner edge of the rim", 15.0, 305, 15, 0);
    at("outer edge of the glass", 15.0, 400, 15, 0);
    at("weather icon radius: not the rim", 15.0, 290, -1, 0);
    at("centre of the screen", 15.0, 0, -1, 0);
    at("on the time digits", 9.0, 150, -1, 0);

    /* Every half hour round the dial comes back as itself. */
    int bad = 0;
    for (int s = 0; s < 48; s++) {
        double a = (s / 2.0 - 12.0) * 15.0 * 3.14159265358979323846 / 180.0;
        int h, m;
        if (!mt_rim_to_alarm((int)lround(364 * sin(a)), (int)lround(-364 * cos(a)), &h, &m) || h * 2 + m / 30 != s) {
            bad++;
        }
    }
    printf("%-44s %d bad %s\n", "all 48 half-hour slots", bad, bad ? "FAIL" : "ok");
    fails += bad;

    printf(fails ? "\n%d check(s) FAILED\n" : "\nAll checks passed\n", fails);
    return fails != 0;
}
