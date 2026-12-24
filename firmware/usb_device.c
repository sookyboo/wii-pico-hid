/* SPDX-License-Identifier: MIT */
#include "usb_device.h"
#include "tusb.h"
#include <string.h>

static adapter_t *state;
/* Nintendont selects the GC adapter initialization and mapping by this VID/PID.
 * For private interoperability testing only; do not distribute as Nintendo hardware. */
static const uint8_t device_desc[] = {
    18, 1, 0x00, 0x02, 0, 0, 0, 64, 0x7e, 0x05, 0x37, 0x03,
    0x00, 0x01, 1, 2, 0, 1
};
/* Independent vendor-defined HID descriptor, not a byte-for-byte clone.
 * Reports: 0x21 + 36 input bytes; 0x11 + 4 output bytes; start/stop
 * commands are accepted as short interrupt transfers (ID only). */
static const uint8_t report_desc[] = {
    0x06, 0x00, 0xff,       /* vendor usage page */
    0x09, 0x01, 0xa1, 0x01, /* application collection */
    0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08,
    0x85, 0x21, 0x09, 0x01, 0x95, 36, 0x81, 0x02,
    0x85, 0x11, 0x09, 0x02, 0x95, 4,  0x91, 0x02,
    0x85, 0x13, 0x09, 0x03, 0x95, 1,  0x91, 0x02,
    0x85, 0x14, 0x09, 0x04, 0x95, 1,  0x91, 0x02,
    0xc0
};
static const uint8_t config_desc[] = {
    9, 2, 41, 0, 1, 1, 0, 0x80, 125, /* bus-powered, 250 mA max */
    9, 4, 0, 0, 2, 3, 0, 0, 0,       /* one HID interface, no CDC */
    9, 0x21, 0x11, 0x01, 0, 1, 0x22, sizeof(report_desc), 0,
    7, 5, 0x81, 3, 37, 0, 8,          /* interrupt IN */
    7, 5, 0x02, 3,  5, 0, 8           /* interrupt OUT */
};
_Static_assert(sizeof(config_desc) == 41, "configuration length");
_Static_assert(sizeof(device_desc) == 18, "device descriptor length");
uint8_t const *tud_descriptor_device_cb(void) { return device_desc; }
uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
    return index ? NULL : config_desc;
}
uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) {
    return instance ? NULL : report_desc;
}
uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    static uint16_t desc[32];
    static const char *const strings[] = {NULL, "Wii Pico HID", "GC USB Bridge"};
    if (index == 0) {
        desc[0] = 0x0304;
        desc[1] = 0x0409;
        return desc;
    }
    if (index >= sizeof(strings) / sizeof(strings[0])) return NULL;
    const char *str = strings[index];
    size_t len = strlen(str);
    if (len > 31) len = 31;
    desc[0] = (uint16_t)(0x0300 | (2 * (len + 1)));
    for (size_t i = 0; i < len; i++) desc[i + 1] = (uint8_t)str[i];
    return desc;
}
void gc_usb_init(adapter_t *adapter) {
    state = adapter;
    tud_init(0);
}
void tud_mount_cb(void) { if (state) state->streaming = false; }
void tud_umount_cb(void) { if (state) state->streaming = false; }
void gc_usb_poll(void) {
    tud_task();
    if (!state || !state->streaming || !tud_hid_ready()) return;
    uint8_t report[GC_REPORT_LEN];
    adapter_encode(state, report);
    /* TinyUSB adds the report ID, so pass only the subsequent 36 bytes. */
    tud_hid_report(report[0], report + 1, sizeof(report) - 1);
}
uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t id, hid_report_type_t type,
                               uint8_t *buffer, uint16_t requested) {
    if (instance || !state || id != 0x21 || type != HID_REPORT_TYPE_INPUT) return 0;
    uint8_t report[GC_REPORT_LEN];
    adapter_encode(state, report);
    uint16_t count = requested < GC_REPORT_LEN - 1 ? requested : GC_REPORT_LEN - 1;
    memcpy(buffer, report + 1, count);
    return count;
}
void tud_hid_set_report_cb(uint8_t instance, uint8_t id, hid_report_type_t type,
                           const uint8_t *buffer, uint16_t length) {
    if (instance || !state || (type != HID_REPORT_TYPE_OUTPUT && type != HID_REPORT_TYPE_INVALID)) return;
    if (id == 0) { /* raw interrupt OUT contains report ID */
        if (!length || !buffer) return;
        id = *buffer++;
        --length;
    }
    /* SET_REPORT supplies the ID separately, interrupt OUT does not. */
    adapter_command(state, id, buffer, length);
}
