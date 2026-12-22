/*
 * MontanaTime: the setup screen itself. A plain text form in a large
 * monospace font, driven entirely by key presses. Only LVGL in here, so it
 * can be rendered on a PC by the preview tool; setup.c supplies the keys and
 * does the work.
 */
#include <stdio.h>
#include <string.h>

#include "lvgl.h"

#include "app.h"

LV_FONT_DECLARE(mt_font_mono);

#define C_TEXT lv_color_white()
#define C_LABEL lv_color_hex(0x9AA0A6)
#define C_FOCUS lv_color_hex(0xFFD21F)
#define C_IDLE lv_color_hex(0x4A4F55)
#define C_ERROR lv_color_hex(0xFF6050)
#define C_OK lv_color_hex(0x7BD88F)

#define N_FIELDS 3
#define FIELD_W 524 /* 27 characters; longer text scrolls */
#define FIELD_H 56

static lv_obj_t *s_panel, *s_field[N_FIELDS], *s_status;
static int s_focus;

static lv_obj_t *text(lv_obj_t *parent, const char *txt, lv_color_t color, int y)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, &mt_font_mono, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(l, txt);
    lv_obj_align(l, LV_ALIGN_CENTER, 0, y);
    return l;
}

static lv_obj_t *field(lv_obj_t *parent, const char *value, int max_len, int width, int y)
{
    lv_obj_t *ta = lv_textarea_create(parent);
    lv_obj_remove_style_all(ta);
    lv_obj_set_size(ta, width, FIELD_H);
    lv_obj_align(ta, LV_ALIGN_CENTER, 0, y);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_max_length(ta, max_len);
    lv_obj_set_style_text_font(ta, &mt_font_mono, 0);
    lv_obj_set_style_text_color(ta, C_TEXT, 0);
    lv_obj_set_style_bg_color(ta, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(ta, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(ta, 3, 0);
    lv_obj_set_style_border_color(ta, C_IDLE, 0);
    lv_obj_set_style_border_color(ta, C_FOCUS, LV_STATE_FOCUSED);
    lv_obj_set_style_pad_hor(ta, 8, 0);
    lv_obj_set_style_pad_ver(ta, 8, 0);
    /* A solid bar cursor, shown only in the field being edited. */
    lv_obj_set_style_border_side(ta, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(ta, 3, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(ta, C_FOCUS, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_remove_flag(ta, LV_OBJ_FLAG_CLICKABLE);
    lv_textarea_set_text(ta, value);
    return ta;
}

static void focus(int i)
{
    s_focus = i;
    for (int k = 0; k < N_FIELDS; k++) {
        if (k == i) {
            lv_obj_add_state(s_field[k], LV_STATE_FOCUSED);
            lv_textarea_set_cursor_pos(s_field[k], LV_TEXTAREA_CURSOR_LAST);
        } else {
            lv_obj_remove_state(s_field[k], LV_STATE_FOCUSED);
        }
    }
}

bool setup_ui_is_open(void)
{
    return s_panel != NULL;
}

void setup_ui_open(const char *ssid, const char *password, const char *zip, const char *place)
{
    if (s_panel) {
        return;
    }
    s_panel = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_panel);
    lv_obj_set_size(s_panel, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(s_panel, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_panel, LV_OBJ_FLAG_CLICKABLE); /* swallow touches meant for the clock face */

    text(s_panel, "MONTANATIME SETUP", C_FOCUS, -292);

    text(s_panel, "Wi-Fi name", C_LABEL, -228);
    s_field[0] = field(s_panel, ssid, 32, FIELD_W, -180);
    text(s_panel, "Wi-Fi password", C_LABEL, -116);
    s_field[1] = field(s_panel, password, 63, FIELD_W, -68);
    text(s_panel, "Zip code", C_LABEL, -4);
    s_field[2] = field(s_panel, zip, 5, 5 * 19 + 28, 44);
    lv_textarea_set_accepted_chars(s_field[2], "0123456789");

    s_status = text(s_panel, "", C_LABEL, 136);
    lv_obj_set_width(s_status, 560);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_MODE_WRAP);

    text(s_panel, "Enter=next  Esc=exit", C_LABEL, 250);
    text(s_panel, "Enter on zip saves", C_LABEL, 292);

    char now[80];
    snprintf(now, sizeof(now), "Now set to\n%s", place[0] ? place : "the built-in default");
    setup_ui_status(now, MT_STATUS_INFO);
    focus(ssid[0] ? (zip[0] ? 0 : 2) : 0);
}

void setup_ui_close(void)
{
    if (s_panel) {
        lv_obj_delete(s_panel);
        s_panel = NULL;
    }
}

void setup_ui_status(const char *msg, int kind)
{
    if (!s_panel) {
        return;
    }
    lv_obj_set_style_text_color(s_status, kind == MT_STATUS_ERROR ? C_ERROR : kind == MT_STATUS_OK ? C_OK : C_LABEL, 0);
    lv_label_set_text(s_status, msg);
}

void setup_ui_get(char *ssid, size_t ssid_size, char *password, size_t password_size, char *zip, size_t zip_size)
{
    snprintf(ssid, ssid_size, "%s", lv_textarea_get_text(s_field[0]));
    snprintf(password, password_size, "%s", lv_textarea_get_text(s_field[1]));
    snprintf(zip, zip_size, "%s", lv_textarea_get_text(s_field[2]));
}

int setup_ui_key(int key)
{
    if (!s_panel) {
        return MT_SETUP_NONE;
    }
    switch (key) {
    case MT_KEY_ESC:
        return MT_SETUP_CANCEL;
    case MT_KEY_ENTER:
        if (s_focus == N_FIELDS - 1) {
            return MT_SETUP_SUBMIT;
        }
        focus(s_focus + 1);
        break;
    case MT_KEY_DOWN:
        focus((s_focus + 1) % N_FIELDS);
        break;
    case MT_KEY_UP:
        focus((s_focus + N_FIELDS - 1) % N_FIELDS);
        break;
    case MT_KEY_BACKSPACE:
        lv_textarea_delete_char(s_field[s_focus]);
        break;
    default:
        if (key >= 0x20 && key <= 0x7E) {
            lv_textarea_add_char(s_field[s_focus], (uint32_t)key);
        }
        break;
    }
    return MT_SETUP_NONE;
}
