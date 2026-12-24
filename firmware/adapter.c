/* SPDX-License-Identifier: MIT */
#include "adapter.h"
#include <string.h>

static int find(const adapter_t *a, const void *owner) {
    if (!owner) return -1;
    for (int i = 0; i < ACTIVE_PORTS; ++i)
        if (a->ports[i].owner == owner) return i;
    return -1;
}
int adapter_claim(adapter_t *a, const void *owner) {
    if (!owner) return -1;
    int current = find(a, owner);
    if (current >= 0) return current;
    for (int i = 0; i < ACTIVE_PORTS; ++i) {
        if (!a->ports[i].owner) {
            a->ports[i] = (adapter_port_t){.owner = owner};
            return i;
        }
    }
    return -1;
}
void adapter_release(adapter_t *a, const void *owner) {
    int i = find(a, owner);
    if (i >= 0) a->ports[i] = (adapter_port_t){0};
}
bool adapter_update(adapter_t *a, const void *owner, const pad_input_t *input) {
    int i = find(a, owner);
    if (i < 0 || !input) return false;
    a->ports[i].connected = true;
    a->ports[i].input = *input;
    return true;
}
static int32_t clamp(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? lo : v > hi ? hi : v;
}
static uint8_t axis(int32_t value, bool invert) {
    /* Clamp before negating: safe even for malformed INT32_MIN values. */
    value = clamp(value, -512, 511);
    if (invert) value = clamp(-value, -512, 511);
    return (uint8_t)((value + 512) / 4);
}
static uint8_t trigger(int32_t value) {
    return (uint8_t)((clamp(value, 0, 1023) * 255 + 511) / 1023);
}
void adapter_encode(const adapter_t *a, uint8_t out[GC_REPORT_LEN]) {
    memset(out, 0, GC_REPORT_LEN);
    out[0] = 0x21;
    for (int i = 0; i < GC_PORTS; ++i) {
        uint8_t *p = &out[1 + i * GC_PORT_BYTES];
        p[3] = p[4] = p[5] = p[6] = 128;
        if (i >= ACTIVE_PORTS || !a->ports[i].connected) continue;
        const pad_input_t *s = &a->ports[i].input;
        p[0] = 0x10;   /* wired GameCube pad status; independent virtual port */
        p[1] = (uint8_t)(s->buttons & 0xff);
        p[2] = (uint8_t)((s->buttons >> 8) & 0x0f);
        p[3] = axis(s->x, false);
        p[4] = axis(s->y, true);
        p[5] = axis(s->cx, false);
        p[6] = axis(s->cy, true);
        p[7] = trigger(s->lt);
        p[8] = trigger(s->rt);
        /* A GameCube trigger has an analog travel and a separate full-click. */
        if (s->lt >= 920) p[2] |= 0x08;
        if (s->rt >= 920) p[2] |= 0x04;
    }
}
bool adapter_command(adapter_t *a, uint8_t command, const uint8_t *payload, size_t length) {
    (void)payload;
    switch (command) {
    case 0x13:  /* start reporting */
        if (length > 1) return false;
        a->streaming = true;
        return true;
    case 0x14:  /* stop reporting */
        if (length > 1) return false;
        a->streaming = false;
        return true;
    case 0x11:  /* four motor bytes; accepted but deliberately not forwarded in v0.1 */
        return length == 4 && payload != NULL;
    default:
        return false;
    }
}
