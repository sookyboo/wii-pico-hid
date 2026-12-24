/* Test double only. This is not a substitute for compiling the Pico SDK. */
#ifndef MOCK_TUSB_H
#define MOCK_TUSB_H
#include <stdbool.h>
#include <stdint.h>
typedef enum {
    HID_REPORT_TYPE_INVALID = 0, HID_REPORT_TYPE_INPUT = 1,
    HID_REPORT_TYPE_OUTPUT = 2, HID_REPORT_TYPE_FEATURE = 3
} hid_report_type_t;
bool tud_init(uint8_t rhport);
void tud_task(void);
bool tud_hid_ready(void);
bool tud_hid_report(uint8_t id, const void *report, uint16_t length);
uint8_t const *tud_descriptor_device_cb(void);
uint8_t const *tud_descriptor_configuration_cb(uint8_t index);
uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid);
uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance);
void tud_mount_cb(void);
void tud_umount_cb(void);
uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t id, hid_report_type_t type,
                               uint8_t *buffer, uint16_t requested);
void tud_hid_set_report_cb(uint8_t instance, uint8_t id, hid_report_type_t type,
                           const uint8_t *buffer, uint16_t length);
#endif
