/*
 * MontanaTime: shared types and module entry points.
 */
#pragma once

#include <stdbool.h>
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

/* Fetch the next 24 hourly forecasts into out[]; returns count, or -1 on failure. */
int weather_fetch(mt_wx_hour_t *out, int max);

void face_create(void);          /* call with the display lock held */

void alarm_init(void);
void alarm_tick(time_t now);     /* call about once a second from the worker task */
void alarm_open_editor(void);    /* call from LVGL context (e.g. a click handler) */
