#!/usr/bin/env python3
"""Optional live Linux test using PyUSB. Selects and claims only our Pico."""
import argparse
import sys
import time

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--seconds", default=15, type=float)
    args = p.parse_args()
    if args.seconds <= 0:
        p.error("--seconds must be positive")
    try:
        import usb.core
        import usb.util
    except ImportError:
        sys.exit("Install PyUSB (Debian/Ubuntu: python3-usb) and libusb first.")
    devices = []
    for d in usb.core.find(find_all=True, idVendor=0x057E, idProduct=0x0337):
        # Do not detach a genuine Nintendo adapter.
        if usb.util.get_string(d, d.iManufacturer) == "Wii Pico HID":
            devices.append(d)
    if len(devices) != 1:
        sys.exit(f"Expected one Wii Pico HID device, found {len(devices)}.")
    d = devices[0]
    detached = False
    claimed = False
    try:
        if d.is_kernel_driver_active(0):
            d.detach_kernel_driver(0)
            detached = True
        usb.util.claim_interface(d, 0)
        claimed = True
        d.write(0x02, [0x13], timeout=1000)
        until = time.monotonic() + args.seconds
        last = None
        while time.monotonic() < until:
            try:
                data = bytes(d.read(0x81, 37, timeout=1000))
            except usb.core.USBTimeoutError:
                print("No input packet (check start command/USB service).", flush=True)
                continue
            if len(data) != 37 or data[0] != 0x21:
                raise RuntimeError(f"Unexpected report: {data.hex(' ')}")
            if data != last:
                print(" | ".join(f"P{i+1}: {data[1+i*9:10+i*9].hex(' ')}"
                                 for i in range(4)), flush=True)
                last = data
    finally:
        if claimed:
            try:
                d.write(0x02, [0x14], timeout=100)
            except usb.core.USBError:
                pass
            usb.util.release_interface(d, 0)
        if detached:
            try:
                d.attach_kernel_driver(0)
            except usb.core.USBError:
                print("Could not reattach kernel driver; unplug/replug.", file=sys.stderr)
        usb.util.dispose_resources(d)

if __name__ == "__main__":
    main()
