/*
 * MontanaTime: shared types and module entry points.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "almanac.h"

/* ---------- settings (persisted in NVS) ---------- */

typedef struct {
    uint32_t version;
    char ssid[33];
    char password[65];
    double lat;          /* degrees north */
    double lon;          /* degrees east  */
    char tz[48];         /* POSIX TZ string */
    bool fahrenheit;
    bool alarm_on;
    uint8_t alarm_hour;
    uint8_t alarm_min;
    uint8_t snooze_min;
    uint8_t volume;      /* 0..100 */
    char alarm_file[64]; /* WAV or MP3 on /spiffs */
    char zip[6];         /* US zip code that lat, lon and tz were looked up from; "" if never */
    char place[48];      /* "Helena, Montana", from the same lookup */
} mt_settings_t;

extern mt_settings_t g_set;

void settings_load(void);
void settings_save(void);

/* ---------- model shared between the worker task and the display ---------- */

#define MT_WX_HOURS 24
#define MT_MAX_SPANS 4
#define MT_SUN_STEP_S 300                               /* sun altitude sample spacing */
#define MT_SUN_SAMPLES (ALM_WINDOW_S / MT_SUN_STEP_S + 1) /* covers the 24 h window, both ends */

typedef struct {
    time_t t;       /* start of the forecast hour, UTC */
    float temp;     /* in the configured unit */
    uint8_t code;   /* WMO weather code */
    bool is_day;
} mt_wx_hour_t;

typedef struct {
    uint32_t revision; /* bumped on every change so the display knows to redraw */

    alm_span_t sun[MT_MAX_SPANS];
    int n_sun;
    time_t sun_from;                 /* time of sun_alt[0] */
    float sun_alt[MT_SUN_SAMPLES];   /* sun altitude, degrees, every MT_SUN_STEP_S */
    alm_span_t moon[MT_MAX_SPANS];
    int n_moon;
    float moon_illum; /* 0..1 */
    float moon_phase; /* degrees: 0 new, 90 first quarter, 180 full, 270 last quarter */

    mt_wx_hour_t wx[MT_WX_HOURS];
    int n_wx;

    bool wifi_up;
} mt_model_t;

extern mt_model_t g_model;
void model_lock(void);
void model_unlock(void);

/* True once NTP (or anything else) has set a plausible wall-clock time. */
bool time_is_valid(void);

/* ---------- modules ---------- */

void net_start(void);            /* Wi-Fi station + SNTP */
bool net_is_connected(void);
void net_set_wifi(const char *ssid, const char *password); /* switch network now; does not save */
bool net_wait_connected(int timeout_ms);

/* Recalculate the almanac and fetch the weather as soon as possible (e.g. after a change of place). */
void app_refresh_now(void);

/* Fetch the next 24 hourly forecasts into out[]; returns count, or -1 on failure. */
int weather_fetch(mt_wx_hour_t *out, int max);

void face_create(void);          /* call with the display lock held */

void alarm_init(void);
void alarm_tick(time_t now);     /* call about once a second from the worker task */
void alarm_open_editor(void);    /* call from LVGL context (e.g. a click handler) */
bool alarm_is_ringing(void);
/* Both from LVGL context; they save, play a short confirmation sound and refresh the face. */
void alarm_set(int hour, int min);  /* sets the time and switches the alarm on */
void alarm_set_enabled(bool on);

/* Touch offset from the centre of the dial, in pixels -> alarm time on the nearest half hour.
   False if the touch is not on the rim. */
bool mt_rim_to_alarm(int dx, int dy, int *hour, int *min);

void brightness_init(void);      /* call with the display lock held */
/* Backlight percent wanted for a sun altitude: night_pct at -6 deg or lower, day_pct at +6 or higher. */
int mt_brightness_for_sun(double alt_deg, int night_pct, int day_pct);
/* One step of at most `step` percent from current towards target. */
int mt_brightness_step(int current, int target, int step);

/* ---------- USB keyboard ---------- */

/* Key presses are ASCII (US layout) or one of these. */
#define MT_KEY_BACKSPACE 0x08
#define MT_KEY_ENTER 0x0A
#define MT_KEY_ESC 0x1B
#define MT_KEY_UP 0x80
#define MT_KEY_DOWN 0x81

typedef struct {
    uint8_t prev[6];         /* key codes held down in the previous report */
    bool caps;
    uint8_t held_code;       /* key that auto-repeats while held, 0 if none */
    uint8_t held_key;
    uint32_t next_repeat_ms;
} mt_kbd_state_t;

/* Decode one 8-byte keyboard report into newly pressed keys; returns how many. */
int mt_kbd_decode(mt_kbd_state_t *st, const uint8_t *report, int len, uint32_t now_ms, uint8_t *out, int max);
/* The held key again if it is time for it to repeat, otherwise 0. */
int mt_kbd_repeat(mt_kbd_state_t *st, uint32_t now_ms);
void mt_kbd_reset(mt_kbd_state_t *st);

void usb_kbd_start(void);
bool usb_kbd_present(void);
uint32_t usb_kbd_plug_count(void); /* goes up each time a keyboard is plugged in */
int usb_kbd_read(void);            /* next key press, or 0 if none */

/* ---------- zip code lookup ---------- */

typedef struct {
    double lat, lon;
    char tz[48];    /* POSIX TZ string */
    char place[48]; /* "Helena, Montana" */
} mt_geo_t;

enum { MT_GEO_OK = 0, MT_GEO_NOT_FOUND, MT_GEO_NO_ZONE, MT_GEO_ERROR };

bool mt_geo_zip_ok(const char *zip);                               /* exactly five digits */
const char *mt_geo_posix_tz(const char *zone_name);                /* "America/Denver" -> rule, or NULL */
int mt_geo_parse(const char *json, const char *zip, mt_geo_t *out); /* MT_GEO_* */
int geo_lookup_zip(const char *zip, mt_geo_t *out);                /* MT_GEO_*; needs the network */

/* ---------- setup screen ---------- */

enum { MT_SETUP_NONE = 0, MT_SETUP_SUBMIT, MT_SETUP_CANCEL };
enum { MT_STATUS_INFO = 0, MT_STATUS_OK, MT_STATUS_ERROR };

void setup_init(void);           /* call with the display lock held */
void setup_ui_open(const char *ssid, const char *password, const char *zip, const char *place);
void setup_ui_close(void);
bool setup_ui_is_open(void);
int setup_ui_key(int key);       /* MT_SETUP_* */
void setup_ui_status(const char *msg, int kind);
void setup_ui_get(char *ssid, size_t ssid_size, char *password, size_t password_size, char *zip, size_t zip_size);
