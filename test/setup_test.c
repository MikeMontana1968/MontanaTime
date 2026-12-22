/*
 * Host test for the setup logic: keyboard decoding, time zone table, zip lookup parsing.
 * cJSON comes from ESP-IDF (components/json/cJSON). From this folder:
 *   gcc -O2 -Wall -DMT_HOST_TEST -I ../main -I $IDF/components/json/cJSON setup_test.c \
 *       ../main/kbd_decode.c ../main/geo.c $IDF/components/json/cJSON/cJSON.c -lm -o setup_test
 */
#include <stdio.h>
#include <string.h>

#include "app.h"

static int fails;

static void check_str(const char *what, const char *got, const char *want)
{
    bool ok = got && want ? strcmp(got, want) == 0 : got == want;
    printf("%-46s %-28s %s\n", what, got ? got : "(null)", ok ? "ok" : "FAIL");
    if (!ok) {
        printf("    wanted: %s\n", want ? want : "(null)");
        fails++;
    }
}

static void check_int(const char *what, long got, long want)
{
    printf("%-46s %-28ld %s\n", what, got, got == want ? "ok" : "FAIL");
    if (got != want) {
        printf("    wanted: %ld\n", want);
        fails++;
    }
}

/* Type a sequence of {modifier, key code} pairs, releasing between each; returns what came out. */
static const char *type(mt_kbd_state_t *st, const uint8_t (*strokes)[2], int count)
{
    static char out[64];
    int n = 0;
    uint32_t t = 0;
    for (int i = 0; i < count; i++) {
        uint8_t down[8] = { strokes[i][0], 0, strokes[i][1] }, up[8] = { 0 }, keys[6];
        int k = mt_kbd_decode(st, down, 8, t += 10, keys, 6);
        for (int j = 0; j < k; j++) {
            out[n++] = (char)keys[j];
        }
        mt_kbd_decode(st, up, 8, t += 10, keys, 6);
    }
    out[n] = '\0';
    return out;
}

int main(void)
{
    mt_kbd_state_t st = { 0 };
    uint8_t keys[6];

    /* "Hi-5!" : Shift+h, i, -, 5, Shift+1 */
    const uint8_t s1[][2] = { { 0x02, 0x0B }, { 0, 0x0C }, { 0, 0x2D }, { 0, 0x22 }, { 0x20, 0x1E } };
    check_str("typing with shift", type(&st, s1, 5), "Hi-5!");

    /* Password punctuation: @ # $ _ { | " ? / \ */
    const uint8_t s2[][2] = { { 2, 0x1F }, { 2, 0x20 }, { 2, 0x21 }, { 2, 0x2D }, { 2, 0x2F },
                              { 2, 0x31 }, { 2, 0x34 }, { 2, 0x38 }, { 0, 0x38 }, { 0, 0x31 } };
    check_str("punctuation", type(&st, s2, 10), "@#$_{|\"?/\\");

    /* Caps lock: on, "a" -> A, Shift+a -> a, off, "a" -> a */
    const uint8_t s3[][2] = { { 0, 0x39 }, { 0, 0x04 }, { 2, 0x04 }, { 0, 0x39 }, { 0, 0x04 } };
    check_str("caps lock", type(&st, s3, 5), "Aaa");

    /* Keypad digits and special keys */
    const uint8_t s4[][2] = { { 0, 0x59 }, { 0, 0x61 }, { 0, 0x62 } };
    check_str("keypad 1 9 0", type(&st, s4, 3), "190");
    const uint8_t s5[][2] = { { 0, 0x28 }, { 0, 0x29 }, { 0, 0x2A }, { 0, 0x2B }, { 2, 0x2B }, { 0, 0x51 }, { 0, 0x52 }, { 0, 0x58 } };
    const char *sp = type(&st, s5, 8);
    const char want_sp[] = { MT_KEY_ENTER, MT_KEY_ESC, MT_KEY_BACKSPACE, (char)MT_KEY_DOWN, (char)MT_KEY_UP,
                             (char)MT_KEY_DOWN, (char)MT_KEY_UP, MT_KEY_ENTER, 0 };
    check_int("Enter Esc Bksp Tab Shift+Tab Down Up KpEnter", strcmp(sp, want_sp), 0);

    /* Two keys overlapping (fast typing): a down, then a+b down, then b only */
    mt_kbd_reset(&st);
    uint8_t r1[8] = { 0, 0, 0x04 }, r2[8] = { 0, 0, 0x04, 0x05 }, r3[8] = { 0, 0, 0x05 }, r0[8] = { 0 };
    int n = mt_kbd_decode(&st, r1, 8, 0, keys, 6);
    n += mt_kbd_decode(&st, r2, 8, 10, keys + n, 6 - n);
    n += mt_kbd_decode(&st, r3, 8, 20, keys + n, 6 - n);
    check_int("rollover gives each key once", n == 2 && keys[0] == 'a' && keys[1] == 'b', 1);
    mt_kbd_decode(&st, r0, 8, 30, keys, 6);

    /* Auto-repeat: hold Backspace */
    uint8_t bk[8] = { 0, 0, 0x2A };
    mt_kbd_decode(&st, bk, 8, 1000, keys, 6);
    check_int("no repeat before the delay", mt_kbd_repeat(&st, 1400), 0);
    check_int("repeat after the delay", mt_kbd_repeat(&st, 1460), MT_KEY_BACKSPACE);
    check_int("not again straight away", mt_kbd_repeat(&st, 1470), 0);
    check_int("again one period later", mt_kbd_repeat(&st, 1525), MT_KEY_BACKSPACE);
    mt_kbd_decode(&st, r0, 8, 1600, keys, 6);
    check_int("no repeat after release", mt_kbd_repeat(&st, 3000), 0);

    uint8_t over[8] = { 0, 0, 1, 1, 1, 1, 1, 1 };
    check_int("rollover-error report ignored", mt_kbd_decode(&st, over, 8, 0, keys, 6), 0);
    check_int("short report ignored", mt_kbd_decode(&st, bk, 3, 0, keys, 6), 0);

    /* Time zones */
    check_str("America/Denver", mt_geo_posix_tz("America/Denver"), "MST7MDT,M3.2.0,M11.1.0");
    check_str("America/Phoenix", mt_geo_posix_tz("America/Phoenix"), "MST7");
    check_str("America/New_York", mt_geo_posix_tz("America/New_York"), "EST5EDT,M3.2.0,M11.1.0");
    check_str("America/Indiana/Indianapolis", mt_geo_posix_tz("America/Indiana/Indianapolis"), "EST5EDT,M3.2.0,M11.1.0");
    check_str("America/Indiana/Tell_City", mt_geo_posix_tz("America/Indiana/Tell_City"), "CST6CDT,M3.2.0,M11.1.0");
    check_str("America/Chicago", mt_geo_posix_tz("America/Chicago"), "CST6CDT,M3.2.0,M11.1.0");
    check_str("America/Los_Angeles", mt_geo_posix_tz("America/Los_Angeles"), "PST8PDT,M3.2.0,M11.1.0");
    check_str("America/Anchorage", mt_geo_posix_tz("America/Anchorage"), "AKST9AKDT,M3.2.0,M11.1.0");
    check_str("Pacific/Honolulu", mt_geo_posix_tz("Pacific/Honolulu"), "HST10");
    check_str("Europe/Paris (not US)", mt_geo_posix_tz("Europe/Paris"), NULL);

    check_int("zip 59601 ok", mt_geo_zip_ok("59601"), 1);
    check_int("zip 5960 rejected", mt_geo_zip_ok("5960"), 0);
    check_int("zip 5960a rejected", mt_geo_zip_ok("5960a"), 0);

    /* The service's real answer for 59601 (captured 2026-12-21). */
    const char *helena =
        "{\"results\":[{\"id\":5656882,\"name\":\"Helena\",\"latitude\":46.59271,\"longitude\":-112.03611,"
        "\"elevation\":1237.0,\"feature_code\":\"PPLA\",\"country_code\":\"US\",\"timezone\":\"America/Denver\","
        "\"population\":32091,\"postcodes\":[\"59601\",\"59602\",\"59604\",\"59620\",\"59623\",\"59624\",\"59625\",\"59626\"],"
        "\"country\":\"United States\",\"admin1\":\"Montana\",\"admin2\":\"Lewis and Clark County\"}],"
        "\"generationtime_ms\":0.1}";
    mt_geo_t g = { 0 };
    check_int("parse 59601", mt_geo_parse(helena, "59601", &g), MT_GEO_OK);
    check_str("  place", g.place, "Helena, Montana");
    check_str("  time zone", g.tz, "MST7MDT,M3.2.0,M11.1.0");
    check_int("  latitude x 1e5", (long)(g.lat * 1e5 + 0.5), 4659271);
    check_int("  longitude x 1e5", (long)(g.lon * 1e5 - 0.5), -11203611);
    check_int("result that does not list the zip", mt_geo_parse(helena, "59699", &g), MT_GEO_NOT_FOUND);
    check_int("no results", mt_geo_parse("{\"generationtime_ms\":0.1}", "00000", &g), MT_GEO_NOT_FOUND);
    check_int("not JSON", mt_geo_parse("<html>busy</html>", "59601", &g), MT_GEO_ERROR);

    printf(fails ? "\n%d check(s) FAILED\n" : "\nAll checks passed\n", fails);
    return fails != 0;
}
