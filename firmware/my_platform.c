/* SPDX-License-Identifier: MIT */
#include <btstack_run_loop.h>
#include <pico/cyw43_arch.h>
#include <uni.h>
#include "sdkconfig.h"
#include "adapter.h"
#include "usb_device.h"

static adapter_t adapter;
static btstack_timer_source_t usb_timer;
static void usb_tick(btstack_timer_source_t *timer) {
    gc_usb_poll();
    btstack_run_loop_set_timer(timer, 1);
    btstack_run_loop_add_timer(timer);
}
static void platform_init(int argc, const char **argv) {
    (void)argc;
    (void)argv;
    gc_usb_init(&adapter);
    btstack_run_loop_set_timer_handler(&usb_timer, usb_tick);
    btstack_run_loop_set_timer(&usb_timer, 1);
    btstack_run_loop_add_timer(&usb_timer);
}
static void platform_on_init_complete(void) {
    /* Do not delete the bonding keys on every start, as the demo does. */
    uni_bt_start_scanning_and_autoconnect_unsafe();
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 0);
}
static void platform_connected(uni_hid_device_t *d) {
    (void)d;
}
static uni_error_t platform_ready(uni_hid_device_t *d) {
    int port = adapter_claim(&adapter, d);
    if (port < 0) return UNI_ERROR_NO_SLOTS;
    logi("Wii Pico HID: accepted player %d\n", port + 1);
    if (adapter.ports[0].owner && adapter.ports[1].owner)
        uni_bt_stop_scanning_safe();
    return UNI_ERROR_SUCCESS;
}
static void platform_disconnected(uni_hid_device_t *d) {
    bool was_full = adapter.ports[0].owner && adapter.ports[1].owner;
    adapter_release(&adapter, d);
    if (was_full && (!adapter.ports[0].owner || !adapter.ports[1].owner))
        uni_bt_start_scanning_and_autoconnect_safe();
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN,
                       adapter.ports[0].connected || adapter.ports[1].connected);
}
static void platform_data(uni_hid_device_t *d, uni_controller_t *ctl) {
    if (ctl->klass != UNI_CONTROLLER_CLASS_GAMEPAD) return;
    const uni_gamepad_t *g = &ctl->gamepad;
    pad_input_t s = {.x = g->axis_x, .y = g->axis_y, .cx = g->axis_rx,
                     .cy = g->axis_ry, .lt = g->brake, .rt = g->throttle};
    if (g->buttons & BUTTON_A) s.buttons |= PAD_A;
    if (g->buttons & BUTTON_B) s.buttons |= PAD_B;
    if (g->buttons & BUTTON_X) s.buttons |= PAD_X;
    if (g->buttons & BUTTON_Y) s.buttons |= PAD_Y;
    if (g->dpad & DPAD_LEFT) s.buttons |= PAD_LEFT;
    if (g->dpad & DPAD_RIGHT) s.buttons |= PAD_RIGHT;
    if (g->dpad & DPAD_DOWN) s.buttons |= PAD_DOWN;
    if (g->dpad & DPAD_UP) s.buttons |= PAD_UP;
    if (g->misc_buttons & MISC_BUTTON_START) s.buttons |= PAD_START;
    if (g->buttons & BUTTON_SHOULDER_R) s.buttons |= PAD_Z;
    if (g->buttons & BUTTON_SHOULDER_L) s.buttons |= PAD_L_CLICK;
    bool was_active = adapter.ports[0].connected || adapter.ports[1].connected;
    if (adapter_update(&adapter, d, &s) && !was_active)
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1);
}
static const uni_property_t *platform_property(uni_property_idx_t idx) {
    (void)idx;
    return NULL;
}
static void platform_oob(uni_platform_oob_event_t event, void *data) {
    (void)event;
    (void)data;
}
struct uni_platform *get_my_platform(void) {
    static struct uni_platform p = {
        .name = "Wii Pico HID",
        .init = platform_init,
        .on_init_complete = platform_on_init_complete,
        .on_device_connected = platform_connected,
        .on_device_ready = platform_ready,
        .on_device_disconnected = platform_disconnected,
        .on_controller_data = platform_data,
        .get_property = platform_property,
        .on_oob_event = platform_oob,
    };
    return &p;
}
