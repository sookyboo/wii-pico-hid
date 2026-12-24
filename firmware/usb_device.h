/* SPDX-License-Identifier: MIT */
#ifndef WII_PICO_USB_DEVICE_H
#define WII_PICO_USB_DEVICE_H
#include "adapter.h"
void gc_usb_init(adapter_t *adapter);
void gc_usb_poll(void);
#endif
