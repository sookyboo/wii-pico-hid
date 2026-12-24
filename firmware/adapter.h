/* SPDX-License-Identifier: MIT */
#ifndef WII_PICO_ADAPTER_H
#define WII_PICO_ADAPTER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { GC_PORTS = 4, ACTIVE_PORTS = 2, GC_PORT_BYTES = 9, GC_REPORT_LEN = 37 };
enum {
    PAD_A = 1u << 0, PAD_B = 1u << 1, PAD_X = 1u << 2, PAD_Y = 1u << 3,
    PAD_LEFT = 1u << 4, PAD_RIGHT = 1u << 5, PAD_DOWN = 1u << 6,
    PAD_UP = 1u << 7, PAD_START = 1u << 8, PAD_Z = 1u << 9,
    PAD_R_CLICK = 1u << 10, PAD_L_CLICK = 1u << 11
};
typedef struct {
    uint16_t buttons;
    int32_t x, y, cx, cy;  /* Bluepad32 coordinates: right/down positive */
    int32_t lt, rt;        /* 0 .. 1023 */
} pad_input_t;
typedef struct {
    const void *owner;
    bool connected;
    pad_input_t input;
} adapter_port_t;
typedef struct {
    adapter_port_t ports[ACTIVE_PORTS];
    bool streaming;
} adapter_t;

int adapter_claim(adapter_t *a, const void *owner);
void adapter_release(adapter_t *a, const void *owner);
bool adapter_update(adapter_t *a, const void *owner, const pad_input_t *input);
void adapter_encode(const adapter_t *a, uint8_t out[GC_REPORT_LEN]);
bool adapter_command(adapter_t *a, uint8_t command, const uint8_t *payload, size_t length);
#endif
