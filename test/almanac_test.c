/*
 * Host-side check of the almanac math. Build and run on a PC:
 *   gcc -O2 -I ../main almanac_test.c ../main/almanac.c -lm -o almanac_test
 *   ./almanac_test
 */
#define _USE_MATH_DEFINES
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "almanac.h"

static int failures;

/* Days-from-civil, so the test does not depend on the PC's time zone. */
static time_t utc(int y, int m, int d, int hh, int mm)
{
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long days = era * 146097 + (long)doe - 719468;
    return (time_t)days * 86400 + hh * 3600 + mm * 60;
}

static void expect_near(const char *what, time_t got, time_t want, int tol_s)
{
    long diff = (long)(got - want);
    int ok = labs(diff) <= tol_s;
    printf("%-34s %s  (off by %+ld s, tolerance %d s)\n", what, ok ? "ok  " : "FAIL", diff, tol_s);
    failures += !ok;
}

static void print_spans(const char *name, const alm_span_t *s, int n, int tz_h)
{
    for (int i = 0; i < n; i++) {
        long a = (long)((s[i].start + tz_h * 3600) % 86400), b = (long)((s[i].end + tz_h * 3600) % 86400);
        printf("  %s span %d: %02ld:%02ld %s -> %02ld:%02ld %s\n", name, i,
               a / 3600, a % 3600 / 60, s[i].start_is_rise ? "rise" : "(window start)",
               b / 3600, b % 3600 / 60, s[i].end_is_set ? "set" : "(window end)");
    }
}

int main(void)
{
    alm_span_t s[4];
    int n;

    /* Greenwich, 2024-06-20 (solstice). Published: sunrise 03:43 UTC, sunset 20:21 UTC. */
    n = alm_sun_spans(utc(2024, 6, 20, 0, 0), 51.4779, 0.0, s, 4);
    print_spans("Greenwich sun", s, n, 0);
    if (n != 1) { printf("FAIL: expected 1 sun span, got %d\n", n); failures++; }
    expect_near("Greenwich solstice sunrise", s[0].start, utc(2024, 6, 20, 3, 43), 120);
    expect_near("Greenwich solstice sunset", s[0].end, utc(2024, 6, 20, 20, 21), 120);

    /* Helena MT, 2026-12-21 (MST = UTC-7). NOAA calculator: rise ~08:11, set ~16:43 MST. */
    n = alm_sun_spans(utc(2026, 12, 21, 7, 0), 46.5891, -112.0391, s, 4);
    print_spans("Helena sun", s, n, -7);
    expect_near("Helena winter sunrise", s[0].start, utc(2026, 12, 21, 15, 11), 180);
    expect_near("Helena winter sunset", s[0].end, utc(2026, 12, 21, 23, 43), 180);

    /* Tromso in polar night and midnight sun. */
    n = alm_sun_spans(utc(2026, 12, 21, 0, 0), 69.65, 18.96, s, 4);
    printf("%-34s %s  (%d spans)\n", "Tromso polar night: sun never up", n == 0 ? "ok  " : "FAIL", n);
    failures += n != 0;
    n = alm_sun_spans(utc(2026, 6, 21, 0, 0), 69.65, 18.96, s, 4);
    int all_day = n == 1 && !s[0].start_is_rise && !s[0].end_is_set;
    printf("%-34s %s  (%d spans)\n", "Tromso midnight sun: up all day", all_day ? "ok  " : "FAIL", n);
    failures += !all_day;

    /* Moon phase: total lunar eclipse (so exactly full) 2025-03-14 06:59 UTC; new moon 2024-04-08 18:21 UTC (solar eclipse). */
    double ph, il;
    il = alm_moon_illumination(utc(2025, 3, 14, 6, 59), &ph);
    printf("%-34s %s  (%.1f%%, phase %.1f deg)\n", "Full moon 2025-03-14", il > 0.995 ? "ok  " : "FAIL", il * 100, ph);
    failures += !(il > 0.995);
    il = alm_moon_illumination(utc(2024, 4, 8, 18, 21), &ph);
    printf("%-34s %s  (%.1f%%, phase %.1f deg)\n", "New moon 2024-04-08", il < 0.005 ? "ok  " : "FAIL", il * 100, ph);
    failures += !(il < 0.005);

    /* During the 2024-04-08 eclipse the moon and sun share the sky: altitudes must agree closely
       (after ~1 deg of lunar parallax) at Dallas at totality, 18:42 UTC. */
    double sa = alm_sun_altitude(utc(2024, 4, 8, 18, 42), 32.78, -96.80);
    double ma = alm_moon_altitude(utc(2024, 4, 8, 18, 42), 32.78, -96.80);
    int close = fabs(sa - ma) < 1.2;
    printf("%-34s %s  (sun %.2f, moon %.2f deg)\n", "Eclipse: moon sits on the sun", close ? "ok  " : "FAIL", sa, ma);
    failures += !close;

    /* Moon spans for Helena today, printed for eyeballing against a published almanac. */
    n = alm_moon_spans(utc(2026, 12, 21, 7, 0), 46.5891, -112.0391, s, 4);
    print_spans("Helena moon", s, n, -7);

    printf("\n%s\n", failures ? "FAILURES" : "All checks passed");
    return failures != 0;
}
