/*
 * MontanaTime: USB keyboard reports -> key presses. Plain C, tested on a PC
 * (test/setup_test.c).
 *
 * Input is the 8-byte "boot protocol" report every USB keyboard can send:
 * modifier bits, a reserved byte, then up to six key codes held down.
 * Output is ASCII for a US layout plus the MT_KEY_* codes in app.h.
 */
#include <string.h>

#include "app.h"

#define MOD_SHIFT 0x22 /* left or right shift */

#define REPEAT_DELAY_MS 450
#define REPEAT_PERIOD_MS 60

/* Key codes 0x2D..0x38: unshifted and shifted characters. */
static const char s_punct[] = "-=[]\\#;'`,./";
static const char s_punct_shift[] = "_+{}|~:\"~<>?";
static const char s_digit_shift[] = "!@#$%^&*()";

static int translate(uint8_t code, bool shift, bool caps)
{
    if (code >= 0x04 && code <= 0x1D) { /* a..z */
        int c = 'a' + (code - 0x04);
        return (shift != caps) ? c - 32 : c;
    }
    if (code >= 0x1E && code <= 0x27) { /* 1..9, 0 */
        int i = code - 0x1E;
        return shift ? s_digit_shift[i] : "1234567890"[i];
    }
    if (code >= 0x2D && code <= 0x38) {
        return shift ? s_punct_shift[code - 0x2D] : s_punct[code - 0x2D];
    }
    if (code >= 0x59 && code <= 0x61) { /* keypad 1..9 */
        return '1' + (code - 0x59);
    }
    switch (code) {
    case 0x28: /* Enter */
    case 0x58: /* keypad Enter */
        return MT_KEY_ENTER;
    case 0x29:
        return MT_KEY_ESC;
    case 0x2A:
        return MT_KEY_BACKSPACE;
    case 0x2B:
        return shift ? MT_KEY_UP : MT_KEY_DOWN; /* Tab / Shift+Tab move between fields */
    case 0x2C:
        return ' ';
    case 0x51:
        return MT_KEY_DOWN;
    case 0x52:
        return MT_KEY_UP;
    case 0x62:
        return '0'; /* keypad 0 */
    case 0x63:
        return '.'; /* keypad . */
    default:
        return 0;
    }
}

int mt_kbd_decode(mt_kbd_state_t *st, const uint8_t *report, int len, uint32_t now_ms, uint8_t *out, int max)
{
    if (len < 8) {
        return 0;
    }
    bool shift = (report[0] & MOD_SHIFT) != 0;
    const uint8_t *keys = report + 2;
    int n = 0;

    if (keys[0] == 0x01) { /* "too many keys held" filler: ignore the report */
        return 0;
    }
    for (int i = 0; i < 6; i++) {
        uint8_t code = keys[i];
        if (code == 0 || memchr(st->prev, code, 6)) {
            continue; /* not pressed, or was already down */
        }
        if (code == 0x39) {
            st->caps = !st->caps;
            continue;
        }
        int key = translate(code, shift, st->caps);
        if (key && n < max) {
            out[n++] = (uint8_t)key;
            st->held_code = code;
            st->held_key = (uint8_t)key;
            st->next_repeat_ms = now_ms + REPEAT_DELAY_MS;
        }
    }
    if (st->held_code && !memchr(keys, st->held_code, 6)) {
        st->held_code = 0; /* released */
    }
    memcpy(st->prev, keys, 6);
    return n;
}

int mt_kbd_repeat(mt_kbd_state_t *st, uint32_t now_ms)
{
    if (!st->held_code || (int32_t)(now_ms - st->next_repeat_ms) < 0) {
        return 0;
    }
    st->next_repeat_ms = now_ms + REPEAT_PERIOD_MS;
    return st->held_key;
}

void mt_kbd_reset(mt_kbd_state_t *st)
{
    bool caps = st->caps;
    memset(st, 0, sizeof(*st));
    st->caps = caps;
}
