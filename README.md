# Wii Pico HID — Nintendont prototype v0.1

Connect one or two **Bluetooth-capable Xbox One / Xbox Series controllers** to
Nintendont on an original Wii through the Pico's native USB device port.
Only Pico W and Pico 2 W are targets. A normal Pico has no Bluetooth radio.

**Status:** buildable prototype. The portable packet encoder and USB callbacks
have passed host-side unit tests, and the Pico W ARM firmware has compiled into
a UF2 using the current Bluepad32 and Pico SDK checkouts. Bluetooth and USB
timing, enumeration on a Wii, and gameplay have not been hardware-tested.

## Design

    Xbox 1 --- Bluetooth Classic or BLE ---+
                                            |
    Xbox 2 --- Bluetooth Classic or BLE ---+-- Pico W -- USB -- Wii/Nintendont

* Use Bluepad32 with its bundled BTstack and the Pico SDK's CYW43 driver for
  gamepad hosting, pairing, report parsing and normalized gamepad state.
* Use TinyUSB on the Pico's **native USB interface**, HID only (no CDC).
* Advertise the USB interoperation ID 057e:0337 for private use, so Nintendont
  selects its built-in GameCube adapter initialization and port map. This is
  not an official Nintendo device or a byte-exact adapter clone. The USB
  strings clearly identify the project. Do not use another vendor's ID in a
  distributed product; an assigned ID plus a custom Nintendont configuration
  would be appropriate for that.
* The host initializes with an interrupt OUT byte 0x13. The Pico supplies
  report 0x21 + four nine-byte port records (37 bytes total) on endpoint 0x81.
  The two other ports report disconnected. Both Xbox pads are independent,
  not merged.
* Accept 0x11 rumble commands without activating motors in v0.1. Support
  0x14 stop-reporting. No other adapter commands currently implemented.
* Run USB servicing from a 1 ms BTstack timer in the normal Bluetooth event
  loop, avoiding a cross-core hand-off. Actual USB polling is 8 ms.
* Do not delete bonding keys at startup. Assign the first available player
  slot when a controller becomes ready. No persistent player-to-address
  mapping, so power-cycle/reconnection order may alter player numbers.
* BOOTSEL must be held for two seconds after the firmware has started to open
  a 60-second pairing window. The LED blinks while that window is open. New
  controller addresses accepted during pairing are saved in Bluepad32's
  persistent allowlist. Outside pairing mode only allowlisted controllers can
  connect. Existing bonds and allowlist entries are retained across restarts.
  Slots are marked connected after the first valid gamepad report, and cleared
  on Bluetooth disconnect. There is no arbitrary idle timeout because HID
  controllers may only send changes.

## Build on Linux

Install the ARM compiler, Python 3.9+, CMake, Make, Git, libnewlib and C++ runtime
for ARM. Example on Debian/Ubuntu (package names vary across distros):

```sh
sudo apt update
sudo apt install git cmake make python3 g++ gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib
```

Obtain dependencies in a directory outside this project; do not use an
untrusted firmware image or unofficial dependency installer.

```sh
mkdir -p "$HOME/pico-deps"
cd "$HOME/pico-deps"
git clone --branch 2.2.0 --recursive https://github.com/raspberrypi/pico-sdk.git
git clone --recursive https://github.com/ricardoquesada/bluepad32.git
```

The Bluepad32 Pico W example currently recommends Pico SDK 2.2 or newer. The
build script uses Bluepad32's bundled BTstack because current Bluepad32 uses the
HIDS Host API, which is absent from the Pico SDK's bundled BTstack. It stages
that dependency and supplies the legacy HIDS filenames expected by the Pico SDK
CMake files, leaving the original dependency checkouts untouched. The successful
Pico W build used Bluepad32 revision `d49ff7afb30ea29317d913b1fdea4434515cfe6e`
and Pico SDK revision `a1438dff1d38bd9c65dbd693f0e5db4b9ae91779`. The script
prints the revisions used for each build.

Back in the extracted `wii-pico-hid` directory:

```sh
./build.py --board pico_w --bluepad32 "$HOME/pico-deps/bluepad32" --sdk "$HOME/pico-deps/pico-sdk"
```

For the newer board, substitute `--board pico2_w`.
The script stages a separate copy of the Bluepad32 source tree and its Pico
example, replaces only the example platform integration in that copy, and adds
the independent adapter and TinyUSB code to the existing target. It never
changes the original dependency checkout. It disables USB stdio (UART is
enabled) before compiling and uses the Bluepad32 checkout's bundled BTstack.
It copies the resulting UF2 to
`build/wii-pico-hid-pico_w.uf2` or `build/wii-pico-hid-pico2_w.uf2` only
after a successful build. The per-build staging directory is retained for
debugging. It may consume disk space; delete old staging directories after
successful builds. Do not flash a stale UF2 if the current build fails.

## Flash and test

1. Hold BOOTSEL while plugging Pico into your computer; release when the
   mass-storage bootloader appears.
2. Copy the UF2 for your board to the bootloader volume. Wait for it to reboot.
3. Disconnect it from the computer and plug the same USB data cable into the
   original Wii. For initial testing use Nintendont with games on SD, leaving
   other USB devices unplugged.
4. After the firmware starts, hold BOOTSEL for two seconds. The LED should
   blink to show the 60-second pairing window. Turn on Bluetooth-capable Xbox
   controller 1, hold its pairing button until it flashes rapidly and wait for
   the connection. Pair controller 2 during the same window if desired.
   The LED stops blinking when the pairing window closes and illuminates while
   at least one gamepad has sent input.
5. Start Nintendont with the Wii Remote and launch a locally owned GameCube
   game. Enable USB/HID controller support if the installed Nintendont version
   exposes that option; set Native Control off and MaxPads to at least 2 if
   those options are present. A matching modern release should include the
   057e:0337 built-in mapping; do not install a cIOS, IOS patch or Bloopair
   for this approach. Remove conflicting controller.ini overrides if needed
   (back them up first).
6. In a game with two-player support, try separate inputs, unplug/switch off
   one Xbox pad, verify the other stays active, then reconnect.
7. On Linux you can test the USB device separately before the Wii. After
   installing the distro's PyUSB package and libusb, use
   `python3 tests/probe_usb.py --seconds 30` (USB permissions may require sudo).
   It claims only a device with the Pico's manufacturer string, sends 0x13,
   checks the report header/length, and prints each changing 9-byte slot.
   Unconnected slots must begin with 00; connected slots with 10.

Use a real data-capable USB cable. Xbox One models 1537 and 1697 lack standard
Bluetooth and won't pair directly. Bluetooth-capable Xbox One controllers
such as 1708 may use Classic with older controller firmware or BLE with newer
firmware. Xbox Series controllers use BLE. No downgrade required in principle;
real pairing should be verified with the specific pad.

### Button mapping

| Xbox | Virtual GameCube |
|---|---|
| A/B/X/Y, D-pad | same labelled buttons |
| Left stick / right stick | main stick / C-stick |
| Menu | Start |
| RB | Z |
| LB | L digital click |
| LT / RT | analog L / R, plus a digital click near full travel |
| View, Xbox, stick clicks, Share | unused |

The analog range is 0–255 for each axis, centered at 128; Y is inverted from
Bluepad32's normalized coordinate system. Triggers preserve the analog travel.
The native Nintendont adapter configuration may treat its power-button
combination (Start + Z + L + R) as an exit command, so avoid it accidentally.

## Tests and release gates

```sh
./tests/run.sh
```

Tests compile the portable code using a host C compiler and validate exact
packet offsets, neutral/disconnected state, independent player slots, rejection
of a third player, bounded axis/trigger conversion, command parsing, USB
descriptor layout, report IDs and short control requests. USB tests use a small
mock of the TinyUSB interface, **not** the real stack.

Remaining release gates:

1. On Linux, verify correct enumeration (057e:0337), endpoint directions and
   lengths, no reports before start, and neutral packets.
2. Pair one Xbox controller and verify every input in the USB probe.
3. Pair two, confirm independent state, power cycle and reconnect, test
   Bluetooth Classic + BLE variants if available.
4. On Wii, verify detection with Nintendont, launch a game from SD and then
   test USB storage coexistence. Test boot with no pad, one pad, two pads,
   reconnect, and actual multiplayer. Use a normal Wii Remote for menus.
5. Add true rumble and persistent player assignment after basic input is
   validated.

No stock Wii title, Wii System Menu, Bloopair, Wii U IOSU, or motion-control
emulation is in scope. Nintendont only.

## References and licenses

* Bluepad32 (Apache-2.0; depend on upstream, don't vendor in this ZIP):
  https://github.com/ricardoquesada/bluepad32
  https://github.com/ricardoquesada/bluepad32/tree/main/examples/pico_w
  https://github.com/ricardoquesada/bluepad32/blob/main/docs/supported_gamepads.md
* Pico SDK and its bundled TinyUSB dependency:
  https://github.com/raspberrypi/pico-sdk
* BTstack (bundled with Bluepad32):
  https://github.com/bluekitchen/btstack
* Nintendont, used as a protocol reference, not linked or copied:
  https://github.com/FIX94/Nintendont/blob/master/kernel/HID.c
  https://github.com/FIX94/Nintendont/blob/master/controllerconfigs/controller_Nintendo_Wii_U_GameCube_Adapter.ini
* Protocol reference (adapter commands, endpoint sizes):
  https://hidmaestro.org/docs/sdk/gamecube-adapter/

New project code is MIT-licensed; individual upstream dependency licenses still
apply to a built firmware. Neither of the earlier Wii U archives is required:
Bluepad32 replaces the ESP32 relay's Xbox input code, and Nintendont already
has the USB controller support we need.
