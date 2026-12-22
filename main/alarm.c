/*
 * Alarm: plays a WAV or MP3 through the ES8311 codec at the set time, with
 * Snooze / Stop on the touchscreen and a simple editor (tap the time to open it).
 *
 * alarm_tick() runs in the worker task and owns the state machine. Touch handlers
 * run in the LVGL task and only raise request flags.
 */
#include <stdio.h>
#include <string.h>

#include "audio_player.h"
#include "bsp/esp-bsp.h"
#include "esp_codec_dev.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

#include "app.h"

static const char *TAG = "alarm";

#define RING_MAX_S (10 * 60) /* give up after ten minutes of ringing */
#define FALLBACK_FILE "/spiffs/alarm.wav"

typedef enum { ALARM_IDLE, ALARM_RINGING, ALARM_SNOOZED } alarm_state_t;

static alarm_state_t s_state;
static time_t s_ring_started, s_snooze_until, s_last_fired_min = -1;
static volatile bool s_req_stop, s_req_snooze;

static esp_codec_dev_handle_t s_spk;
static bool s_audio_ok;

static lv_obj_t *s_ring_panel, *s_snooze_chip, *s_editor, *s_roller_h, *s_roller_m, *s_switch;

/* ---------- audio ---------- */

static esp_err_t mute_fn(AUDIO_PLAYER_MUTE_SETTING setting)
{
    esp_codec_dev_set_out_mute(s_spk, setting == AUDIO_PLAYER_MUTE);
    if (setting == AUDIO_PLAYER_UNMUTE) {
        esp_codec_dev_set_out_vol(s_spk, g_set.volume);
    }
    return ESP_OK;
}

/* The player calls this with each file's sample rate, bit depth and channel count. */
static esp_err_t clk_set_fn(uint32_t rate, uint32_t bits, i2s_slot_mode_t ch)
{
    esp_codec_dev_sample_info_t fs = {
        .sample_rate = rate,
        .channel = ch,
        .bits_per_sample = bits,
    };
    esp_codec_dev_close(s_spk);
    if (esp_codec_dev_open(s_spk, &fs) != ESP_CODEC_DEV_OK) {
        return ESP_FAIL;
    }
    esp_codec_dev_set_out_vol(s_spk, g_set.volume);
    return ESP_OK;
}

static esp_err_t write_fn(void *buf, size_t len, size_t *written, uint32_t timeout_ms)
{
    int ret = esp_codec_dev_write(s_spk, buf, len);
    *written = len;
    return ret == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL;
}

static void sound_start(void)
{
    if (!s_audio_ok) {
        return;
    }
    FILE *fp = fopen(g_set.alarm_file, "rb");
    if (!fp && strcmp(g_set.alarm_file, FALLBACK_FILE) != 0) {
        ESP_LOGW(TAG, "Cannot open %s, using %s", g_set.alarm_file, FALLBACK_FILE);
        fp = fopen(FALLBACK_FILE, "rb");
    }
    if (!fp) {
        ESP_LOGE(TAG, "No alarm sound file found");
        return;
    }
    /* The player takes ownership of fp and closes it. */
    if (audio_player_play(fp) != ESP_OK) {
        ESP_LOGE(TAG, "Playback failed to start");
    }
}

static void sound_stop(void)
{
    if (s_audio_ok) {
        audio_player_stop();
    }
}

/* ---------- touch UI ---------- */

static void stop_clicked(lv_event_t *e)
{
    s_req_stop = true;
}

static void snooze_clicked(lv_event_t *e)
{
    s_req_snooze = true;
}

static lv_obj_t *make_panel(lv_opa_t opa)
{
    lv_obj_t *p = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, 800, 800);
    lv_obj_set_style_bg_color(p, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(p, opa, 0);
    lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE); /* swallow touches meant for the face */
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    return p;
}

static lv_obj_t *make_button(lv_obj_t *parent, const char *text, lv_color_t color, int w, int h,
                             int x, int y, lv_event_cb_t cb)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, w, h);
    lv_obj_align(btn, LV_ALIGN_CENTER, x, y);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(btn, color, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(lbl);
    return btn;
}

/* Rebuild the alarm widgets for the current state. Takes the display lock itself. */
static void ui_show_state(void)
{
    bsp_display_lock(-1);

    if (s_ring_panel) {
        lv_obj_delete(s_ring_panel);
        s_ring_panel = NULL;
    }
    if (s_snooze_chip) {
        lv_obj_delete(s_snooze_chip);
        s_snooze_chip = NULL;
    }

    if (s_state == ALARM_RINGING) {
        s_ring_panel = make_panel(LV_OPA_90);
        lv_obj_t *title = lv_label_create(s_ring_panel);
        lv_label_set_text_fmt(title, LV_SYMBOL_BELL " %02d:%02d", g_set.alarm_hour, g_set.alarm_min);
        lv_obj_set_style_text_font(title, &lv_font_montserrat_48, 0);
        lv_obj_set_style_text_color(title, lv_color_white(), 0);
        lv_obj_align(title, LV_ALIGN_CENTER, 0, -190);

        char txt[24];
        snprintf(txt, sizeof(txt), "Snooze\n%d min", g_set.snooze_min);
        make_button(s_ring_panel, txt, lv_color_hex(0x2A6FDB), 240, 240, -140, 30, snooze_clicked);
        make_button(s_ring_panel, "Stop", lv_color_hex(0xD23B30), 240, 240, 140, 30, stop_clicked);
    } else if (s_state == ALARM_SNOOZED) {
        struct tm tm;
        localtime_r(&s_snooze_until, &tm);
        char txt[40];
        snprintf(txt, sizeof(txt), "Snoozing to %02d:%02d - cancel", tm.tm_hour, tm.tm_min);
        s_snooze_chip = make_button(lv_layer_top(), txt, lv_color_hex(0x2A6FDB), 420, 64, 0, 180, stop_clicked);
    }

    bsp_display_unlock();
}

/* ----- editor: tap the time on the face ----- */

static void editor_close(void)
{
    if (s_editor) {
        lv_obj_delete_async(s_editor);
        s_editor = NULL;
    }
}

static void editor_cancel(lv_event_t *e)
{
    editor_close();
}

static void editor_save(lv_event_t *e)
{
    g_set.alarm_hour = (uint8_t)lv_roller_get_selected(s_roller_h);
    g_set.alarm_min = (uint8_t)lv_roller_get_selected(s_roller_m);
    g_set.alarm_on = lv_obj_has_state(s_switch, LV_STATE_CHECKED);
    settings_save();
    ESP_LOGI(TAG, "Alarm %s at %02d:%02d", g_set.alarm_on ? "on" : "off", g_set.alarm_hour, g_set.alarm_min);

    model_lock();
    g_model.revision++; /* make the face redraw its alarm indicator */
    model_unlock();
    editor_close();
}

static lv_obj_t *make_roller(lv_obj_t *parent, int count, int selected, int x)
{
    static char opts[60 * 3 + 1];
    char *p = opts;
    for (int i = 0; i < count; i++) {
        p += sprintf(p, i ? "\n%02d" : "%02d", i);
    }
    lv_obj_t *r = lv_roller_create(parent);
    lv_roller_set_options(r, opts, LV_ROLLER_MODE_INFINITE); /* the roller copies the string */
    lv_roller_set_visible_row_count(r, 3);
    lv_obj_set_style_text_font(r, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_font(r, &lv_font_montserrat_48, LV_PART_SELECTED);
    lv_obj_set_width(r, 150);
    lv_obj_align(r, LV_ALIGN_CENTER, x, -50);
    lv_roller_set_selected(r, selected, LV_ANIM_OFF);
    return r;
}

void alarm_open_editor(void)
{
    if (s_editor || s_state == ALARM_RINGING) {
        return;
    }
    s_editor = make_panel(LV_OPA_COVER);

    lv_obj_t *title = lv_label_create(s_editor);
    lv_label_set_text(title, LV_SYMBOL_BELL " Alarm");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, -260);

    s_roller_h = make_roller(s_editor, 24, g_set.alarm_hour, -90);
    s_roller_m = make_roller(s_editor, 60, g_set.alarm_min, 90);

    s_switch = lv_switch_create(s_editor);
    lv_obj_set_size(s_switch, 120, 60);
    lv_obj_align(s_switch, LV_ALIGN_CENTER, 0, 120);
    if (g_set.alarm_on) {
        lv_obj_add_state(s_switch, LV_STATE_CHECKED);
    }

    make_button(s_editor, "Cancel", lv_color_hex(0x505860), 190, 84, -110, 230, editor_cancel);
    make_button(s_editor, "Save", lv_color_hex(0x2E9E5B), 190, 84, 110, 230, editor_save);
}

/* ---------- state machine ---------- */

static void set_state(alarm_state_t st)
{
    s_state = st;
    s_req_stop = false;
    s_req_snooze = false;
    ui_show_state();
}

static void ring_start(time_t now)
{
    ESP_LOGI(TAG, "Alarm ringing");
    s_ring_started = now;
    set_state(ALARM_RINGING);
    sound_start();
}

bool alarm_is_ringing(void)
{
    return s_state == ALARM_RINGING;
}

void alarm_tick(time_t now)
{
    switch (s_state) {
    case ALARM_IDLE: {
        struct tm tm;
        localtime_r(&now, &tm);
        if (g_set.alarm_on && tm.tm_hour == g_set.alarm_hour && tm.tm_min == g_set.alarm_min
            && now / 60 != s_last_fired_min) {
            s_last_fired_min = now / 60; /* fire once per matching minute */
            ring_start(now);
        }
        break;
    }
    case ALARM_RINGING:
        if (s_req_stop || now - s_ring_started > RING_MAX_S) {
            sound_stop();
            set_state(ALARM_IDLE);
        } else if (s_req_snooze) {
            sound_stop();
            s_snooze_until = now + g_set.snooze_min * 60;
            set_state(ALARM_SNOOZED);
        } else if (s_audio_ok && audio_player_get_state() == AUDIO_PLAYER_STATE_IDLE) {
            sound_start(); /* loop the file until stopped */
        }
        break;
    case ALARM_SNOOZED:
        if (s_req_stop) {
            set_state(ALARM_IDLE);
        } else if (now >= s_snooze_until) {
            ring_start(now);
        }
        break;
    }
}

void alarm_init(void)
{
    if (bsp_spiffs_mount() != ESP_OK) {
        ESP_LOGW(TAG, "SPIFFS not mounted: no built-in alarm sound");
    }

    s_spk = bsp_audio_codec_speaker_init();
    if (!s_spk) {
        ESP_LOGE(TAG, "Speaker codec init failed: alarm will be silent");
        return;
    }
    audio_player_config_t cfg = {
        .mute_fn = mute_fn,
        .clk_set_fn = clk_set_fn,
        .write_fn = write_fn,
        .priority = 5,
        .coreID = tskNO_AFFINITY,
    };
    if (audio_player_new(cfg) != ESP_OK) {
        ESP_LOGE(TAG, "Audio player init failed: alarm will be silent");
        return;
    }
    s_audio_ok = true;
}
