#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
test_dir="$(mktemp -d)"
trap 'rm -rf "$test_dir"' EXIT HUP INT TERM
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -Ifirmware \
    firmware/adapter.c tests/test_adapter.c -o "$test_dir/test_adapter"
"$test_dir/test_adapter"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -Ifirmware -Itests/mock \
    firmware/adapter.c firmware/usb_device.c tests/test_usb.c -o "$test_dir/test_usb"
"$test_dir/test_usb"
