/* SPDX-License-Identifier: MIT */
#include "adapter.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static void expect_empty(const uint8_t *p) {
    const uint8_t empty[9] = {0, 0, 0, 128, 128, 128, 128, 0, 0};
    assert(memcmp(p, empty, sizeof empty) == 0);
}
int main(void) {
    adapter_t a = {0};
    uint8_t report[GC_REPORT_LEN];
    int first, second, third;
    assert(!a.streaming);
    adapter_encode(&a, report);
    assert(report[0] == 0x21);
    for (int i = 0; i < 4; ++i) expect_empty(report + 1 + 9*i);
    assert(adapter_claim(&a, NULL) < 0);
    assert(adapter_claim(&a, &first) == 0);
    assert(adapter_claim(&a, &first) == 0);
    assert(adapter_claim(&a, &second) == 1);
    assert(adapter_claim(&a, &third) < 0);
    assert(!adapter_update(&a, &first, NULL));
    adapter_encode(&a, report);
    expect_empty(report + 1);
    pad_input_t s = {.buttons = PAD_A | PAD_UP | PAD_START | PAD_Z,
                     .x = 511, .y = -512, .cx = -512, .cy = 511,
                     .lt = 1023, .rt = 512};
    pad_input_t t = {.buttons = PAD_B | PAD_LEFT | PAD_R_CLICK,
                     .x = 0, .y = 0, .cx = 0, .cy = 0};
    assert(adapter_update(&a, &first, &s));
    assert(adapter_update(&a, &second, &t));
    assert(!adapter_update(&a, &third, &s));
    adapter_encode(&a, report);
    const uint8_t expected[] = {
        0x21, 0x10, 0x81, 0x0b, 255, 255, 0, 0, 255, 128,
        0x10, 0x12, 0x04, 128, 128, 128, 128, 0, 0
    };
    assert(!memcmp(report, expected, sizeof expected));
    expect_empty(report + 19);
    expect_empty(report + 28);
    adapter_release(&a, &first);
    adapter_encode(&a, report);
    expect_empty(report + 1);
    assert(!memcmp(report + 10, expected + 10, 9));
    assert(adapter_claim(&a, &third) == 0);
    assert(!adapter_update(&a, &first, &s));
    adapter_encode(&a, report);
    expect_empty(report + 1);
    s = (pad_input_t){.x=INT32_MIN,.y=INT32_MIN,.cx=INT32_MAX,.cy=INT32_MAX,
                      .lt=INT32_MIN,.rt=INT32_MAX};
    assert(adapter_update(&a, &third, &s));
    adapter_encode(&a, report);
    assert(report[4] == 0 && report[5] == 255 && report[6] == 255 && report[7] == 0);
    assert(report[8] == 0 && report[9] == 255 && report[3] == 0x04);
    assert(adapter_command(&a, 0x13, NULL, 0) && a.streaming);
    assert(!adapter_command(&a, 0x13, NULL, 2));
    assert(!adapter_command(&a, 0x11, NULL, 4));
    uint8_t motors[4] = {0,1,0,1};
    assert(adapter_command(&a, 0x11, motors, 4));
    assert(!adapter_command(&a, 0x11, motors, 3));
    assert(!adapter_command(&a, 0x99, NULL, 0));
    assert(adapter_command(&a, 0x14, NULL, 0) && !a.streaming);
    puts("adapter packet, two-player isolation, disconnect, clamping, commands: PASS");
    return 0;
}
