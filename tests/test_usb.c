/* SPDX-License-Identifier: MIT */
#include "tusb.h"
#include "usb_device.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned int sends;
static uint8_t wire[37];
static bool ready = true;
bool tud_init(uint8_t rhport) { assert(rhport == 0); return true; }
void tud_task(void) {}
bool tud_hid_ready(void) { return ready; }
bool tud_hid_report(uint8_t id, const void *report, uint16_t length) {
    assert(id == 0x21 && length == 36);
    wire[0] = id;
    memcpy(wire+1, report, length);
    sends++;
    return true;
}
int main(void) {
    adapter_t a = {0};
    gc_usb_init(&a);
    const uint8_t *d = tud_descriptor_device_cb();
    assert(d[0] == 18 && d[1] == 1 && d[8] == 0x7e && d[9] == 5 && d[10] == 0x37 && d[11] == 3);
    const uint8_t *c = tud_descriptor_configuration_cb(0);
    assert(c[2] == 41 && c[4] == 1 && c[13] == 2);
    assert(c[29] == 0x81 && c[31] == 37 && c[36] == 0x02 && c[38] == 5);
    assert(!tud_descriptor_configuration_cb(1));
    assert(tud_hid_descriptor_report_cb(0) && !tud_hid_descriptor_report_cb(1));
    assert(tud_descriptor_string_cb(0,0)[1] == 0x409);
    assert(!tud_descriptor_string_cb(3,0));
    tud_mount_cb();
    gc_usb_poll();
    assert(sends == 0);
    const uint8_t start = 0x13;
    tud_hid_set_report_cb(0,0,HID_REPORT_TYPE_OUTPUT,&start,1);
    assert(a.streaming);
    int owner;
    assert(adapter_claim(&a,&owner) == 0);
    pad_input_t input = {.buttons=PAD_Y};
    assert(adapter_update(&a,&owner,&input));
    gc_usb_poll();
    assert(sends == 1 && wire[0] == 0x21 && wire[1] == 0x10 && wire[2] == 8 && wire[10] == 0);
    ready = false;
    gc_usb_poll();
    assert(sends == 1);
    ready = true;
    uint8_t get[36];
    assert(tud_hid_get_report_cb(0,0x21,HID_REPORT_TYPE_INPUT,get,36) == 36);
    assert(!memcmp(get,wire+1,36));
    assert(tud_hid_get_report_cb(0,0x21,HID_REPORT_TYPE_INPUT,get,2) == 2);
    assert(!tud_hid_get_report_cb(0,0x22,HID_REPORT_TYPE_INPUT,get,36));
    assert(!tud_hid_get_report_cb(0,0x21,HID_REPORT_TYPE_FEATURE,get,36));
    const uint8_t stop = 0x14;
    tud_hid_set_report_cb(0,0,HID_REPORT_TYPE_OUTPUT,&stop,1);
    gc_usb_poll();
    assert(sends == 1 && !a.streaming);
    tud_hid_set_report_cb(0,0x13,HID_REPORT_TYPE_OUTPUT,NULL,0);
    assert(a.streaming);
    tud_umount_cb();
    assert(!a.streaming);
    tud_hid_set_report_cb(0,0,HID_REPORT_TYPE_OUTPUT,NULL,0);
    tud_hid_set_report_cb(1,0,HID_REPORT_TYPE_OUTPUT,&start,1);
    assert(!a.streaming);
    puts("USB descriptors, start/stop commands, ID placement, report bounds: PASS (mock transport)");
    return 0;
}
