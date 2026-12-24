/* SPDX-License-Identifier: MIT */
#include <btstack_run_loop.h>
#include <hardware/gpio.h>
#include <hardware/regs/io_qspi.h>
#include <hardware/structs/ioqspi.h>
#include <hardware/structs/sio.h>
#include <hardware/sync.h>
#include <pico/cyw43_arch.h>
#include <uni.h>
#include "sdkconfig.h"
#include "adapter.h"
#include "usb_device.h"

#define BOOTSEL_SAMPLE_MS 20u
#define BOOTSEL_HOLD_MS 2000u
#define PAIRING_WINDOW_MS 60000u
#define PAIRING_LED_HALF_PERIOD_MS 250u

static adapter_t adapter;
static btstack_timer_source_t usb_timer;
static bool pairing_open;
static bool bootsel_hold_fired;
static uint16_t bootsel_held_ms;
static uint8_t bootsel_sample_divider;
static uint16_t pairing_elapsed_ms;
static uint16_t led_elapsed_ms;
static bool pairing_led_on;

/* BOOTSEL is wired to QSPI CS, so it must be sampled with XIP briefly
 * unavailable. This follows the Pico SDK TinyUSB RP2040 board routine. */
static bool __no_inline_not_in_flash_func(bootsel_pressed)(void) {
    uint32_t irq_state = save_and_disable_interrupts();
    hw_write_masked(&ioqspi_hw->io[1].ctrl,
                    GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    for (volatile uint32_t settle = 0; settle < 1000; ++settle) {
        __asm volatile("nop");
    }
#if defined(__ARM_ARCH_6M__)
    const uint32_t cs_bit = 1u << 1;
#else
    const uint32_t cs_bit = SIO_GPIO_HI_IN_QSPI_CSN_BITS;
#endif
    bool pressed = (sio_hw->gpio_hi_in & cs_bit) == 0;
    hw_write_masked(&ioqspi_hw->io[1].ctrl,
                    GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    restore_interrupts(irq_state);
    return pressed;
}

static bool any_controller_connected(void) {
    return adapter.ports[0].connected || adapter.ports[1].connected;
}

static void update_led(void) {
    bool on = pairing_open ? pairing_led_on : any_controller_connected();
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, on);
}

static void close_pairing_window(void) {
    if (!pairing_open) return;
    pairing_open = false;
    uni_bt_allowlist_set_enabled_runtime(true);
    update_led();
    logi("Wii Pico HID: pairing window closed\n");
}

static void open_pairing_window(void) {
    pairing_open = true;
    pairing_elapsed_ms = 0;
    led_elapsed_ms = 0;
    pairing_led_on = true;
    uni_bt_allowlist_set_enabled_runtime(false);
    uni_bt_start_scanning_and_autoconnect_unsafe();
    update_led();
    logi("Wii Pico HID: pairing open for 60 seconds\n");
}

static void pairing_tick(void) {
    bootsel_sample_divider += 1;
    if (bootsel_sample_divider >= BOOTSEL_SAMPLE_MS) {
        bootsel_sample_divider = 0;
        if (bootsel_pressed()) {
            if (bootsel_held_ms < BOOTSEL_HOLD_MS)
                bootsel_held_ms += BOOTSEL_SAMPLE_MS;
            if (bootsel_held_ms >= BOOTSEL_HOLD_MS && !bootsel_hold_fired) {
                bootsel_hold_fired = true;
                if (pairing_open)
                    close_pairing_window();
                else
                    open_pairing_window();
            }
        } else {
            bootsel_held_ms = 0;
            bootsel_hold_fired = false;
        }
    }

    if (!pairing_open) return;
    pairing_elapsed_ms += 1;
    led_elapsed_ms += 1;
    if (led_elapsed_ms >= PAIRING_LED_HALF_PERIOD_MS) {
        led_elapsed_ms = 0;
        pairing_led_on = !pairing_led_on;
        update_led();
    }
    if (pairing_elapsed_ms >= PAIRING_WINDOW_MS)
        close_pairing_window();
}

static void usb_tick(btstack_timer_source_t *timer) {
    gc_usb_poll();
    pairing_tick();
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
    /* Enforce the saved allowlist on every boot. A fresh unit pairs by holding
     * BOOTSEL, which opens a temporary window and records accepted addresses. */
    uni_bt_allowlist_set_enabled_runtime(true);
    uni_bt_start_scanning_and_autoconnect_unsafe();
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 0);
}

static void platform_connected(uni_hid_device_t *d) {
    (void)d;
}

static uni_error_t platform_ready(uni_hid_device_t *d) {
    int port = adapter_claim(&adapter, d);
    if (port < 0) return UNI_ERROR_NO_SLOTS;
    if (pairing_open)
        uni_bt_allowlist_add_addr(d->conn.btaddr);
    logi("Wii Pico HID: accepted player %d\n", port + 1);
    if (adapter.ports[0].owner && adapter.ports[1].owner) {
        uni_bt_stop_scanning_unsafe();
        close_pairing_window();
    }
    update_led();
    return UNI_ERROR_SUCCESS;
}

static void platform_disconnected(uni_hid_device_t *d) {
    bool was_full = adapter.ports[0].owner && adapter.ports[1].owner;
    adapter_release(&adapter, d);
    if (was_full && (!adapter.ports[0].owner || !adapter.ports[1].owner))
        uni_bt_start_scanning_and_autoconnect_unsafe();
    update_led();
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
    adapter_update(&adapter, d, &s);
    update_led();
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
