/*
 * The clock face: a 24-hour dial with noon at the top and midnight at the bottom.
 *
 * Everything on the dial is a rolling "next 24 hours": a position clockwise of the
 * red now-marker is in the future, and the position just behind it is ~24 h away.
 *
 * Radii (px from the centre of the 800 x 800 round panel):
 *   364..400  sun arc on the outside edge, coloured by sun altitude (twilight
 *             gradients either side of yellow daylight)
 *   328..364  grey moon arc, directly inside the sun arc, fading in at
 *             moonrise and out at moonset
 *   328..400  hour marks across the full width of both arcs, except at 6, 12,
 *             18 and 24, which get large numerals centred at 364 (both white
 *             with a black outline so they read on yellow, grey or black)
 *   376..400  blinking seconds mark
 *   386..400  green tab at the alarm time, when the alarm is on
 *   342..362  solar-noon triangle, in the moon band, pointing at the sun band
 *   334       temperatures, on the inner edge of the moon band, with their
 *             weather icons inside them at 292, every WX_STEP_H hours on the
 *             half hour
 *   centre    date, HH:MM, current temperature / alarm, moon phase
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

#include "lvgl.h"

#include "app.h"

LV_FONT_DECLARE(mt_font_time);

#define CX 400
#define CY 400

#define R_SUN_OUT 400
#define W_SUN 36
#define R_MOON_OUT 364
#define W_MOON 36
#define R_TICK_OUT 400
#define R_TICK_HOUR 376
#define R_NUMERAL 364
#define R_WX_ICON 292
#define R_WX_TEMP 334
#define WX_STEP_H 3

#define C_BG lv_color_black()
#define C_SUN lv_color_hex(0xFFD21F)
#define C_MOON lv_color_white()
#define C_HOUR_MARK lv_color_hex(0xFBFBFB)
#define C_MOON_ARC lv_color_hex(0x3E4247)
#define MOON_FADE_DEG 10.0f /* the moon arc fades over this much dial (40 minutes) at rise and set */
#define C_DAWN_BLUE lv_color_hex(0x1E6BFF)   /* civil dawn */
#define C_SUNSET lv_color_hex(0xFF6A00)      /* sunset */
#define C_DUSK_BLUE lv_color_hex(0x0A1E6E)   /* end of the evening fade */

/* Sun altitudes (degrees) that anchor the sun-arc gradient. */
#define ALT_DARK (-12.0f)   /* nautical twilight: where the arc starts and ends */
#define ALT_CIVIL (-6.0f)   /* civil dawn */
#define ALT_HORIZON (-0.833f) /* sunrise / sunset */
#define ALT_GOLDEN 6.0f     /* evening: yellow starts turning orange below this */
#define C_NOW lv_color_hex(0xFF4030)
#define C_ALARM lv_color_hex(0x3CFF6B)
#define LONG_PRESS_MS 800 /* long enough that wiping the glass does not set the alarm */
#define C_MOON_DARK lv_color_hex(0x343A40)
#define C_DIM lv_color_hex(0x9AA0A6)
#define C_CLOUD lv_color_hex(0xC4CCD4)
#define C_RAIN lv_color_hex(0x4AA8FF)

static lv_obj_t *s_dial, *s_seconds, *s_time, *s_bottom, *s_date, *s_info, *s_moon;
static float s_sec_angle;        /* where the seconds mark is, dial degrees */
static bool s_sec_on;
static mt_model_t s_snap;          /* copy of g_model used while drawing */
static uint32_t s_drawn_revision = UINT32_MAX;
static int s_drawn_minute = -1;

/* ---------- geometry ---------- */

/* Dial angle in degrees, clockwise from the top, for an hour of the day (noon = 0). */
static float hour_to_angle(float hour)
{
    return (hour - 12.0f) * 15.0f;
}

static float time_to_angle(time_t t)
{
    struct tm tm;
    localtime_r(&t, &tm);
    return hour_to_angle(tm.tm_hour + tm.tm_min / 60.0f + tm.tm_sec / 3600.0f);
}

static void polar(float angle, float r, int *x, int *y)
{
    float a = angle * (float)M_PI / 180.0f;
    *x = CX + (int)lroundf(r * sinf(a));
    *y = CY - (int)lroundf(r * cosf(a));
}

static float norm360(float a)
{
    a = fmodf(a, 360.0f);
    return a < 0 ? a + 360.0f : a;
}

/* ---------- drawing primitives ---------- */

static void draw_line(lv_layer_t *l, int x1, int y1, int x2, int y2, lv_color_t c, int w)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = c;
    d.width = w;
    d.round_start = 1;
    d.round_end = 1;
    d.p1.x = x1;
    d.p1.y = y1;
    d.p2.x = x2;
    d.p2.y = y2;
    lv_draw_line(l, &d);
}

static void draw_radial(lv_layer_t *l, float angle, int r1, int r2, lv_color_t c, int w)
{
    int x1, y1, x2, y2;
    polar(angle, r1, &x1, &y1);
    polar(angle, r2, &x2, &y2);
    draw_line(l, x1, y1, x2, y2, c, w);
}

static void draw_dot(lv_layer_t *l, int x, int y, int r, lv_color_t c)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = c;
    d.bg_opa = LV_OPA_COVER;
    d.radius = LV_RADIUS_CIRCLE;
    lv_area_t a = { x - r, y - r, x + r, y + r };
    lv_draw_rect(l, &d, &a);
}

static void draw_box(lv_layer_t *l, int x1, int y1, int x2, int y2, int radius, lv_color_t c)
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = c;
    d.bg_opa = LV_OPA_COVER;
    d.radius = radius;
    lv_area_t a = { x1, y1, x2, y2 };
    lv_draw_rect(l, &d, &a);
}

/* Arc between two dial angles (clockwise from a0 to a1). */
static void draw_dial_arc(lv_layer_t *l, int r_out, int width, float a0, float a1, lv_color_t c)
{
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.color = c;
    d.width = width;
    d.center.x = CX;
    d.center.y = CY;
    d.radius = r_out;
    if (a1 - a0 >= 360.0f) {
        d.start_angle = 0;
        d.end_angle = 360;
    } else {
        /* LVGL measures from 3 o'clock; the dial measures from 12 o'clock. */
        d.start_angle = norm360(a0 - 90.0f);
        d.end_angle = norm360(a1 - 90.0f);
    }
    lv_draw_arc(l, &d);
}

static void draw_text(lv_layer_t *l, int cx, int cy, const char *txt, const lv_font_t *font, lv_color_t c)
{
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = txt;
    d.text_local = 1; /* txt may live on the caller's stack */
    d.font = font;
    d.color = c;
    d.align = LV_TEXT_ALIGN_CENTER;
    int h = lv_font_get_line_height(font);
    lv_area_t a = { cx - 70, cy - h / 2, cx + 70, cy - h / 2 + h };
    lv_draw_label(l, &d, &a);
}

/* ---------- moon arc ---------- */

/* Grey band for each stretch the moon is up, fading in at a real moonrise and out
   at a real moonset. An end cut by the 24-hour window stays square: it meets its
   other half at the now-marker. */
static void draw_moon_arc(lv_layer_t *l)
{
    const int steps = 12;
    for (int i = 0; i < s_snap.n_moon; i++) {
        const alm_span_t *m = &s_snap.moon[i];
        long len = (long)(m->end - m->start);
        if (len < 60) {
            continue;
        }
        if (len >= ALM_WINDOW_S - 60) {
            draw_dial_arc(l, R_MOON_OUT, W_MOON, 0, 360, C_MOON_ARC); /* up all day */
            continue;
        }
        float a0 = time_to_angle(m->start), a1 = time_to_angle(m->end);
        if (a1 <= a0) {
            a1 += 360.0f;
        }
        float fade = MOON_FADE_DEG < (a1 - a0) / 2 ? MOON_FADE_DEG : (a1 - a0) / 2;
        float f0 = m->start_is_rise ? fade : 0, f1 = m->end_is_set ? fade : 0;

        for (int k = 0; k < steps; k++) {
            lv_color_t c = lv_color_mix(C_MOON_ARC, C_BG, (uint8_t)((2 * k + 1) * 255 / (2 * steps)));
            if (f0 > 0) {
                draw_dial_arc(l, R_MOON_OUT, W_MOON, a0 + f0 * k / steps, a0 + f0 * (k + 1) / steps + 0.2f, c);
            }
            if (f1 > 0) {
                draw_dial_arc(l, R_MOON_OUT, W_MOON, a1 - f1 * (k + 1) / steps - 0.2f, a1 - f1 * k / steps, c);
            }
        }
        /* Slight overlap at window-cut ends so anti-aliasing leaves no hairline there. */
        draw_dial_arc(l, R_MOON_OUT, W_MOON, a0 + f0 - (f0 > 0 ? 0 : 0.5f), a1 - f1 + (f1 > 0 ? 0 : 0.5f), C_MOON_ARC);
    }
}

/* ---------- sun arc: colour follows the sun's altitude ---------- */

static lv_color_t blend(lv_color_t from, lv_color_t to, float lo, float hi, float v)
{
    float f = (v - lo) / (hi - lo);
    f = f < 0 ? 0 : (f > 1 ? 1 : f);
    return lv_color_mix(to, from, (uint8_t)lroundf(f * 255.0f));
}

/*
 * Morning: black (-12 deg) -> blue (civil dawn, -6) -> yellow (sunrise).
 * Evening: yellow (+6) -> orange (sunset) -> dark blue (-12), where the arc ends.
 * Returns false when the sun is too far down to draw anything.
 */
static bool sun_color(float alt, bool rising, lv_color_t *c)
{
    if (alt <= ALT_DARK) {
        return false;
    }
    if (rising) {
        if (alt < ALT_CIVIL) *c = blend(C_BG, C_DAWN_BLUE, ALT_DARK, ALT_CIVIL, alt);
        else *c = blend(C_DAWN_BLUE, C_SUN, ALT_CIVIL, ALT_HORIZON, alt);
    } else {
        if (alt > ALT_HORIZON) *c = blend(C_SUNSET, C_SUN, ALT_HORIZON, ALT_GOLDEN, alt);
        else *c = blend(C_DUSK_BLUE, C_SUNSET, ALT_DARK, ALT_HORIZON, alt);
    }
    return true;
}

static void draw_sun_arc(lv_layer_t *l)
{
    if (s_snap.sun_from == 0) {
        return;
    }
    /* One segment per altitude sample (5 min = 1.25 deg of dial); neighbours of the
       same colour (all of full daylight) are merged into a single arc. */
    float a0 = time_to_angle(s_snap.sun_from);
    float step = MT_SUN_STEP_S / 240.0f; /* 240 s of time per dial degree */
    int run_start = -1;
    lv_color_t run_color = C_BG;
    for (int i = 0; i < MT_SUN_SAMPLES; i++) {
        lv_color_t c = C_BG;
        bool draw = false;
        if (i + 1 < MT_SUN_SAMPLES) {
            float mid = (s_snap.sun_alt[i] + s_snap.sun_alt[i + 1]) / 2.0f;
            draw = sun_color(mid, s_snap.sun_alt[i + 1] >= s_snap.sun_alt[i], &c);
        }
        if (run_start >= 0 && (!draw || !lv_color_eq(c, run_color))) {
            /* Slight overlap so anti-aliased segment edges leave no hairlines. */
            draw_dial_arc(l, R_SUN_OUT, W_SUN, a0 + run_start * step - 0.3f, a0 + i * step + 0.3f, run_color);
            run_start = -1;
        }
        if (draw && run_start < 0) {
            run_start = i;
            run_color = c;
        }
    }
}

/*
 * Local solar noon: a yellow triangle (black outline) in the moon band, pointing at the
 * moment the sun is highest (the peak of the altitude samples, refined with a
 * parabola through the three samples around it).
 */
static void draw_solar_noon(lv_layer_t *l)
{
    if (s_snap.sun_from == 0) {
        return;
    }
    int k = 0;
    for (int i = 1; i < MT_SUN_SAMPLES - 1; i++) { /* the last sample is the first, 24 h on */
        if (s_snap.sun_alt[i] > s_snap.sun_alt[k]) {
            k = i;
        }
    }
    float frac = 0;
    if (k > 0) {
        float a = s_snap.sun_alt[k - 1], b = s_snap.sun_alt[k], c = s_snap.sun_alt[k + 1];
        float denom = a - 2 * b + c;
        if (denom < 0) {
            frac = 0.5f * (a - c) / denom;
        }
    }
    float angle = time_to_angle(s_snap.sun_from) + (k + frac) * (MT_SUN_STEP_S / 240.0f);
    float rad = angle * (float)M_PI / 180.0f;
    float ux = sinf(rad), uy = -cosf(rad); /* outward unit vector */
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.opa = LV_OPA_COVER;
    /* Black underlay first, then the yellow triangle 3 px smaller all round. */
    for (int pass = 0; pass < 2; pass++) {
        float grow = pass == 0 ? 3.0f : 0.0f;
        float tip = R_MOON_OUT - 2 + 2 * grow, base = R_MOON_OUT - 22 - grow, half = 11 + 1.5f * grow;
        d.color = pass == 0 ? lv_color_black() : C_SUN;
        d.p[0].x = CX + tip * ux;
        d.p[0].y = CY + tip * uy;
        d.p[1].x = CX + base * ux - half * uy;
        d.p[1].y = CY + base * uy + half * ux;
        d.p[2].x = CX + base * ux + half * uy;
        d.p[2].y = CY + base * uy - half * ux;
        lv_draw_triangle(l, &d);
    }
}

/* ---------- weather icons (drawn from primitives, about 44 px across) ---------- */

static void icon_sun(lv_layer_t *l, int x, int y, int r)
{
    draw_dot(l, x, y, r, C_SUN);
    for (int i = 0; i < 8; i++) {
        float a = i * (float)M_PI / 4.0f;
        float c = cosf(a), s = sinf(a);
        draw_line(l, x + (int)((r + 4) * c), y + (int)((r + 4) * s),
                  x + (int)((r + 9) * c), y + (int)((r + 9) * s), C_SUN, 3);
    }
}

static void icon_moon(lv_layer_t *l, int x, int y, int r)
{
    draw_dot(l, x, y, r, C_MOON);
    draw_dot(l, x + r / 2, y - r / 3, r - 1, C_BG); /* bite out a crescent */
}

static void icon_cloud(lv_layer_t *l, int x, int y, lv_color_t c)
{
    draw_dot(l, x - 10, y + 3, 9, c);
    draw_dot(l, x + 1, y - 4, 12, c);
    draw_dot(l, x + 12, y + 4, 8, c);
    draw_box(l, x - 10, y + 3, x + 12, y + 12, 4, c);
}

typedef enum { WX_CLEAR, WX_PARTLY, WX_CLOUDY, WX_FOG, WX_RAIN, WX_SNOW, WX_THUNDER } wx_kind_t;

/* WMO weather interpretation codes, as used by Open-Meteo. */
static wx_kind_t wx_kind(uint8_t code)
{
    if (code == 0) return WX_CLEAR;
    if (code <= 2) return WX_PARTLY;
    if (code == 3) return WX_CLOUDY;
    if (code == 45 || code == 48) return WX_FOG;
    if (code >= 95) return WX_THUNDER;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return WX_SNOW;
    if (code >= 51) return WX_RAIN; /* drizzle, rain, freezing rain, showers */
    return WX_CLOUDY;
}

static void draw_wx_icon(lv_layer_t *l, int x, int y, uint8_t code, bool is_day)
{
    switch (wx_kind(code)) {
    case WX_CLEAR:
        if (is_day) icon_sun(l, x, y, 10);
        else icon_moon(l, x, y, 13);
        break;
    case WX_PARTLY:
        if (is_day) icon_sun(l, x - 8, y - 8, 7);
        else icon_moon(l, x - 9, y - 8, 9);
        icon_cloud(l, x + 3, y + 4, C_CLOUD);
        break;
    case WX_CLOUDY:
        icon_cloud(l, x, y, C_CLOUD);
        break;
    case WX_FOG:
        for (int i = -1; i <= 1; i++) {
            draw_line(l, x - 16, y + i * 10, x + 16, y + i * 10, C_CLOUD, 4);
        }
        break;
    case WX_RAIN:
        icon_cloud(l, x, y - 7, C_CLOUD);
        for (int i = -1; i <= 1; i++) {
            draw_line(l, x + i * 10 + 2, y + 10, x + i * 10 - 2, y + 19, C_RAIN, 3);
        }
        break;
    case WX_SNOW:
        icon_cloud(l, x, y - 7, C_CLOUD);
        for (int i = -1; i <= 1; i++) {
            draw_dot(l, x + i * 10, y + 14 + (i == 0 ? 4 : 0), 3, lv_color_white());
        }
        break;
    case WX_THUNDER:
        icon_cloud(l, x, y - 7, C_DIM);
        draw_line(l, x + 3, y + 6, x - 4, y + 14, C_SUN, 3);
        draw_line(l, x - 4, y + 14, x + 4, y + 14, C_SUN, 3);
        draw_line(l, x + 4, y + 14, x - 2, y + 23, C_SUN, 3);
        break;
    }
}

/*
 * Eight slots, 3 h apart, on the half hours (1:30, 4:30, 7:30 ...) so none of
 * them sits behind the time digits at 6 and 18. Each shows the conditions for
 * the hour it falls in and the temperature midway between that hour and the next.
 */
static void draw_weather(lv_layer_t *l)
{
    for (int i = 0; i < s_snap.n_wx; i++) {
        struct tm tm;
        localtime_r(&s_snap.wx[i].t, &tm);
        if (tm.tm_hour % WX_STEP_H != 1) {
            continue;
        }
        float temp = s_snap.wx[i].temp;
        if (i + 1 < s_snap.n_wx) {
            temp = (temp + s_snap.wx[i + 1].temp) / 2.0f;
        }
        float a = hour_to_angle(tm.tm_hour + tm.tm_min / 60.0f + 0.5f);
        int x, y;
        polar(a, R_WX_ICON, &x, &y);
        draw_wx_icon(l, x, y, s_snap.wx[i].code, s_snap.wx[i].is_day);

        char buf[12];
        snprintf(buf, sizeof(buf), "%d\xC2\xB0", (int)lroundf(temp));
        polar(a, R_WX_TEMP, &x, &y);
        draw_text(l, x, y, buf, &lv_font_montserrat_20, lv_color_white());
    }
}

/* ---------- the dial ---------- */

/* Radial stroke with square ends. */
static void draw_stroke(lv_layer_t *l, float angle, int r1, int r2, lv_color_t c, int w)
{
    int x1, y1, x2, y2;
    polar(angle, r1, &x1, &y1);
    polar(angle, r2, &x2, &y2);
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = c;
    d.width = w;
    d.p1.x = x1;
    d.p1.y = y1;
    d.p2.x = x2;
    d.p2.y = y2;
    lv_draw_line(l, &d);
}

/* White text with a black outline: readable over any arc colour. */
static void draw_text_outlined(lv_layer_t *l, int cx, int cy, const char *txt, const lv_font_t *font)
{
    for (int dx = -2; dx <= 2; dx += 2) {
        for (int dy = -2; dy <= 2; dy += 2) {
            if (dx || dy) {
                draw_text(l, cx + dx, cy + dy, txt, font, lv_color_black());
            }
        }
    }
    draw_text(l, cx, cy, txt, font, lv_color_white());
}

static void dial_draw_cb(lv_event_t *e)
{
    lv_layer_t *l = lv_event_get_layer(e);
    bool valid = time_is_valid();

    if (valid) {
        draw_sun_arc(l);
        draw_moon_arc(l);
    }

    /* Big numerals at the four cardinal hours; at the others an outlined mark
       across the full width of both arcs. */
    for (int h = 0; h < 24; h++) {
        float a = hour_to_angle(h);
        if (h % 6 == 0) {
            char buf[4];
            int x, y;
            snprintf(buf, sizeof(buf), "%d", h == 0 ? 24 : h);
            polar(a, R_NUMERAL, &x, &y);
            draw_text_outlined(l, x, y, buf, &lv_font_montserrat_48);
        } else {
            draw_stroke(l, a, R_MOON_OUT - W_MOON - 2, R_SUN_OUT, lv_color_black(), 10);
            draw_stroke(l, a, R_MOON_OUT - W_MOON, R_SUN_OUT, C_HOUR_MARK, 4);
        }
    }

    /* Alarm: a green tab on the outer edge at the alarm time. */
    if (g_set.alarm_on) {
        float a = hour_to_angle(g_set.alarm_hour + g_set.alarm_min / 60.0f);
        draw_dial_arc(l, R_SUN_OUT, 16, a - 4.0f, a + 4.0f, lv_color_black());
        draw_dial_arc(l, R_SUN_OUT, 14, a - 3.5f, a + 3.5f, C_ALARM);
    }

    if (!valid) {
        return;
    }
    draw_solar_noon(l);
    draw_weather(l);

    /* Now-marker: where the current time sits on the 24-hour dial. */
    draw_radial(l, time_to_angle(time(NULL)), R_MOON_OUT - W_MOON - 6, R_SUN_OUT, C_NOW, 4);
}

/* ---------- seconds mark ---------- */

/* A white segment the size of an hour tick, with a black stroke on either side
   so it stays visible when it sits on top of a tick. */
static void seconds_draw_cb(lv_event_t *e)
{
    if (!s_sec_on) {
        return;
    }
    lv_layer_t *l = lv_event_get_layer(e);
    int x1, y1, x2, y2;
    polar(s_sec_angle, R_TICK_HOUR, &x1, &y1);
    polar(s_sec_angle, R_TICK_OUT, &x2, &y2);

    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.p1.x = x1;
    d.p1.y = y1;
    d.p2.x = x2;
    d.p2.y = y2;
    d.color = lv_color_black();
    d.width = 12;
    lv_draw_line(l, &d);
    d.color = lv_color_white();
    d.width = 4;
    lv_draw_line(l, &d);
}

static void seconds_invalidate(void)
{
    int x, y;
    polar(s_sec_angle, (R_TICK_HOUR + R_TICK_OUT) / 2, &x, &y);
    lv_area_t a = { x - 24, y - 24, x + 24, y + 24 };
    lv_obj_invalidate_area(s_seconds, &a);
}

static void seconds_set(float angle, bool on)
{
    if (angle == s_sec_angle && on == s_sec_on) {
        return;
    }
    seconds_invalidate(); /* old position */
    s_sec_angle = angle;
    s_sec_on = on;
    seconds_invalidate(); /* new position */
}

/* ---------- moon phase ---------- */

/* Northern-hemisphere view: waxing lights the right side, waning the left. */
static void moon_draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *l = lv_event_get_layer(e);
    lv_area_t c;
    lv_obj_get_coords(obj, &c);
    int r = lv_area_get_width(&c) / 2 - 1;
    int cx = c.x1 + lv_area_get_width(&c) / 2, cy = c.y1 + lv_area_get_height(&c) / 2;

    draw_dot(l, cx, cy, r, C_MOON_DARK);

    float phase = s_snap.moon_phase;
    float k = cosf(phase * (float)M_PI / 180.0f);
    for (int dy = -r; dy <= r; dy++) {
        float w = sqrtf((float)(r * r - dy * dy));
        float xa, xb; /* lit stretch of this row */
        if (phase < 180.0f) {
            xa = w * k;
            xb = w;
        } else {
            xa = -w;
            xb = -w * k;
        }
        int ia = (int)lroundf(xa), ib = (int)lroundf(xb);
        if (ib > ia) {
            draw_box(l, cx + ia, cy + dy, cx + ib, cy + dy, 0, C_MOON);
        }
    }
}

static const char *moon_phase_name(float phase)
{
    if (phase < 10 || phase >= 350) return "New moon";
    if (phase < 80) return "Waxing crescent";
    if (phase < 100) return "First quarter";
    if (phase < 170) return "Waxing gibbous";
    if (phase < 190) return "Full moon";
    if (phase < 260) return "Waning gibbous";
    if (phase < 280) return "Last quarter";
    return "Waning crescent";
}

/* ---------- once-a-quarter-second update ---------- */

static void update_center(const struct tm *tm, time_t now)
{
    static const char *const days[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    static const char *const months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

    lv_label_set_text_fmt(s_time, "%02d:%02d", tm->tm_hour, tm->tm_min);
    lv_label_set_text_fmt(s_date, "%s %s %d", days[tm->tm_wday], months[tm->tm_mon], tm->tm_mday);

    /* Bottom line: moon phase icon, name and illuminated percentage. */
    lv_label_set_text_fmt(s_info, "%s %d%%", moon_phase_name(s_snap.moon_phase),
                          (int)lroundf(s_snap.moon_illum * 100.0f));
    lv_obj_update_layout(s_info);
    lv_obj_align_to(s_moon, s_info, LV_ALIGN_OUT_LEFT_MID, -10, 0);
    lv_obj_remove_flag(s_moon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(s_moon);

    /* Below the time: temperature for the current hour, plus the alarm time if armed. */
    char temp[40] = "";
    if (!s_snap.wifi_up) {
        snprintf(temp, sizeof(temp), LV_SYMBOL_WARNING " Wi-Fi offline");
    }
    for (int i = 0; i < s_snap.n_wx && s_snap.wifi_up; i++) {
        if (now >= s_snap.wx[i].t && now < s_snap.wx[i].t + 3600) {
            snprintf(temp, sizeof(temp), "%d\xC2\xB0%c", (int)lroundf(s_snap.wx[i].temp),
                     g_set.fahrenheit ? 'F' : 'C');
            break;
        }
    }
    if (g_set.alarm_on) {
        lv_label_set_text_fmt(s_bottom, "%s   " LV_SYMBOL_BELL " %02d:%02d", temp, g_set.alarm_hour, g_set.alarm_min);
    } else {
        lv_label_set_text_fmt(s_bottom, "%s   " LV_SYMBOL_BELL " off", temp);
    }
}

static void tick_cb(lv_timer_t *t)
{
    model_lock();
    uint32_t revision = g_model.revision;
    if (revision != s_drawn_revision) {
        s_snap = g_model;
    }
    model_unlock();

    if (!time_is_valid()) {
        const char *status = g_set.ssid[0] ? (s_snap.wifi_up ? "Waiting for network time" : "Connecting to Wi-Fi")
                                           : "Plug in a USB keyboard to set up";
        if (strcmp(lv_label_get_text(s_info), status) != 0) {
            lv_label_set_text(s_info, status);
        }
        return;
    }

    struct timeval tv;
    gettimeofday(&tv, NULL);
    time_t now = tv.tv_sec;
    struct tm tm;
    localtime_r(&now, &tm);

    /* Seconds mark: steps around the tick ring once a minute and blinks at 1 Hz
       (lit for the first half of each second). */
    seconds_set(tm.tm_sec * 6.0f, tv.tv_usec < 500000);

    int minute = tm.tm_hour * 60 + tm.tm_min;
    if (minute != s_drawn_minute || revision != s_drawn_revision) {
        s_drawn_minute = minute;
        s_drawn_revision = revision;
        update_center(&tm, now);
        lv_obj_invalidate(s_dial);
    }
}

static void time_clicked_cb(lv_event_t *e)
{
    alarm_open_editor();
}

/* Long hold on the rim: set the alarm to that time of day, to the nearest half hour. */
static void dial_long_pressed_cb(lv_event_t *e)
{
    lv_indev_t *indev = lv_indev_active();
    if (!indev) {
        return;
    }
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    int hour, min;
    if (mt_rim_to_alarm(p.x - CX, p.y - CY, &hour, &min)) {
        alarm_set(hour, min);
    }
}

/* Long hold on the bell line: alarm off, or back on at the time it had. */
static void bell_long_pressed_cb(lv_event_t *e)
{
    alarm_set_enabled(!g_set.alarm_on);
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, int y_offset)
{
    lv_obj_t *lbl = lv_label_create(parent);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_set_style_text_color(lbl, color, 0);
    lv_label_set_text(lbl, "");
    lv_obj_align(lbl, LV_ALIGN_CENTER, 0, y_offset);
    return lbl;
}

void face_create(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, C_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    s_dial = lv_obj_create(scr);
    lv_obj_remove_style_all(s_dial);
    lv_obj_set_size(s_dial, 2 * CX, 2 * CY);
    lv_obj_set_pos(s_dial, 0, 0);
    lv_obj_remove_flag(s_dial, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_dial, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_dial, dial_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(s_dial, dial_long_pressed_cb, LV_EVENT_LONG_PRESSED, NULL);

    s_seconds = lv_obj_create(scr);
    lv_obj_remove_style_all(s_seconds);
    lv_obj_set_size(s_seconds, 2 * CX, 2 * CY);
    lv_obj_set_pos(s_seconds, 0, 0);
    lv_obj_remove_flag(s_seconds, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_seconds, seconds_draw_cb, LV_EVENT_DRAW_MAIN, NULL);

    s_info = make_label(scr, &lv_font_montserrat_20, C_DIM, 168);
    lv_obj_set_x(s_info, 20); /* leaves room for the moon icon on its left */
    s_date = make_label(scr, &lv_font_montserrat_28, lv_color_white(), -124);
    s_time = make_label(scr, &mt_font_time, lv_color_white(), 0);
    s_bottom = make_label(scr, &lv_font_montserrat_28, lv_color_white(), 126);
    lv_label_set_text(s_time, "--:--");

    s_moon = lv_obj_create(scr);
    lv_obj_remove_style_all(s_moon);
    lv_obj_set_size(s_moon, 30, 30);
    lv_obj_remove_flag(s_moon, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_moon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(s_moon, moon_draw_cb, LV_EVENT_DRAW_MAIN, NULL);

    /* Tap the time to set the alarm. */
    lv_obj_add_flag(s_time, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_time, 20);
    lv_obj_add_event_cb(s_time, time_clicked_cb, LV_EVENT_CLICKED, NULL);

    /* Long hold on the bell line switches the alarm off (or back on). */
    lv_obj_add_flag(s_bottom, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_bottom, 16);
    lv_obj_add_event_cb(s_bottom, bell_long_pressed_cb, LV_EVENT_LONG_PRESSED, NULL);

    for (lv_indev_t *indev = lv_indev_get_next(NULL); indev; indev = lv_indev_get_next(indev)) {
        lv_indev_set_long_press_time(indev, LONG_PRESS_MS);
    }

    lv_timer_create(tick_cb, 250, NULL);
}
