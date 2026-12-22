/*
 * MontanaTime: USB keyboard on the board's Type-A port (USB host).
 *
 * The HID driver reports devices and key data from its own task, and must not
 * be called back from there, so its callbacks only post to a queue; our task
 * does the opening, closing and reading.
 */
#include <string.h>

#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "usb/hid_host.h"

#include "app.h"

static const char *TAG = "usb_kbd";

typedef struct {
    hid_host_device_handle_t dev;
    bool is_driver_event;
    int event;
} kbd_msg_t;

static QueueHandle_t s_msgs; /* from the HID driver's callbacks to our task */
static QueueHandle_t s_keys; /* decoded key presses, for usb_kbd_read() */
static SemaphoreHandle_t s_lock;
static mt_kbd_state_t s_state;
static volatile int s_keyboards;
static volatile uint32_t s_plug_count;

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void interface_cb(hid_host_device_handle_t dev, const hid_host_interface_event_t event, void *arg)
{
    kbd_msg_t m = { .dev = dev, .is_driver_event = false, .event = event };
    xQueueSend(s_msgs, &m, 0);
}

static void driver_cb(hid_host_device_handle_t dev, const hid_host_driver_event_t event, void *arg)
{
    kbd_msg_t m = { .dev = dev, .is_driver_event = true, .event = event };
    xQueueSend(s_msgs, &m, 0);
}

static void on_connected(hid_host_device_handle_t dev)
{
    hid_host_dev_params_t p;
    if (hid_host_device_get_params(dev, &p) != ESP_OK || p.proto != HID_PROTOCOL_KEYBOARD) {
        return; /* a mouse, or some other HID interface: not ours */
    }
    const hid_host_device_config_t cfg = { .callback = interface_cb };
    if (hid_host_device_open(dev, &cfg) != ESP_OK) {
        ESP_LOGW(TAG, "Could not open keyboard");
        return;
    }
    if (p.sub_class == HID_SUBCLASS_BOOT_INTERFACE) {
        hid_class_request_set_protocol(dev, HID_REPORT_PROTOCOL_BOOT);
        hid_class_request_set_idle(dev, 0, 0); /* report only on changes */
    }
    if (hid_host_device_start(dev) != ESP_OK) {
        ESP_LOGW(TAG, "Could not start keyboard");
        hid_host_device_close(dev);
        return;
    }
    s_keyboards++;
    s_plug_count++;
    ESP_LOGI(TAG, "Keyboard connected");
}

static void on_report(hid_host_device_handle_t dev)
{
    uint8_t report[16], keys[6];
    size_t len = 0;
    if (hid_host_device_get_raw_input_report_data(dev, report, sizeof(report), &len) != ESP_OK) {
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = mt_kbd_decode(&s_state, report, (int)len, now_ms(), keys, sizeof(keys));
    xSemaphoreGive(s_lock);
    for (int i = 0; i < n; i++) {
        xQueueSend(s_keys, &keys[i], 0);
    }
}

static void kbd_task(void *arg)
{
    kbd_msg_t m;
    for (;;) {
        xQueueReceive(s_msgs, &m, portMAX_DELAY);
        if (m.is_driver_event) {
            if (m.event == HID_HOST_DRIVER_EVENT_CONNECTED) {
                on_connected(m.dev);
            }
        } else if (m.event == HID_HOST_INTERFACE_EVENT_INPUT_REPORT) {
            on_report(m.dev);
        } else if (m.event == HID_HOST_INTERFACE_EVENT_DISCONNECTED) {
            hid_host_device_close(m.dev);
            if (s_keyboards > 0) {
                s_keyboards--;
            }
            xSemaphoreTake(s_lock, portMAX_DELAY);
            mt_kbd_reset(&s_state);
            xSemaphoreGive(s_lock);
            ESP_LOGI(TAG, "Keyboard removed");
        }
    }
}

void usb_kbd_start(void)
{
    s_msgs = xQueueCreate(16, sizeof(kbd_msg_t));
    s_keys = xQueueCreate(64, sizeof(uint8_t));
    s_lock = xSemaphoreCreateMutex();

    if (bsp_usb_host_start(BSP_USB_HOST_POWER_MODE_USB_DEV, true) != ESP_OK) {
        ESP_LOGE(TAG, "USB host did not start: no keyboard setup");
        return;
    }
    const hid_host_driver_config_t cfg = {
        .create_background_task = true,
        .task_priority = 5,
        .stack_size = 4096,
        .core_id = tskNO_AFFINITY,
        .callback = driver_cb,
    };
    if (hid_host_install(&cfg) != ESP_OK) {
        ESP_LOGE(TAG, "USB keyboard driver did not start: no keyboard setup");
        return;
    }
    xTaskCreate(kbd_task, "mt_kbd", 4096, NULL, 5, NULL);
}

bool usb_kbd_present(void)
{
    return s_keyboards > 0;
}

uint32_t usb_kbd_plug_count(void)
{
    return s_plug_count;
}

int usb_kbd_read(void)
{
    if (!s_keys) {
        return 0;
    }
    uint8_t key;
    if (xQueueReceive(s_keys, &key, 0) == pdTRUE) {
        return key;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int repeat = mt_kbd_repeat(&s_state, now_ms());
    xSemaphoreGive(s_lock);
    return repeat;
}
