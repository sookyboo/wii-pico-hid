#!/usr/bin/env python3
"""Build a UF2 using a separate staged copy of the upstream Bluepad32 Pico example."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent
TARGET = "bluepad32_picow_example_app"

def run(args, **kwargs):
    print("+", " ".join(map(str, args)), flush=True)
    return subprocess.run(args, check=True, **kwargs)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--bluepad32", required=True, type=Path, help="local Bluepad32 checkout")
    p.add_argument("--sdk", type=Path, default=os.environ.get("PICO_SDK_PATH"))
    p.add_argument("--board", choices=("pico_w", "pico2_w"), default="pico_w")
    p.add_argument("--jobs", type=int, default=min(os.cpu_count() or 2, 8))
    args = p.parse_args()
    src = args.bluepad32.resolve()
    if args.sdk is None:
        p.error("set PICO_SDK_PATH or pass --sdk /path/to/pico-sdk")
    sdk = args.sdk.resolve()
    if not (sdk / "pico_sdk_init.cmake").is_file():
        p.error("not a Pico SDK checkout")
    if not (sdk / "lib/tinyusb/src/tusb.h").is_file():
        p.error("SDK TinyUSB submodule is missing; initialize SDK submodules")
    if not (sdk / "lib/btstack/src/btstack.h").is_file():
        p.error("SDK BTstack submodule is missing; initialize SDK submodules")
    if not (src / "examples/pico_w/src/my_platform.c").is_file():
        p.error("not a compatible Bluepad32 checkout (missing Pico W example)")
    if args.jobs < 1:
        p.error("--jobs must be positive")
    if not shutil.which("cmake"):
        p.error("cmake is not installed")
    if ROOT.is_relative_to(src) or src.is_relative_to(ROOT):
        p.error("keep your Bluepad32 checkout outside the firmware project directory")
    builds = ROOT / "build"
    builds.mkdir(exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix=args.board + "-", dir=builds))
    print("Build staging directory:", stage, flush=True)
    # Preserve all upstream source and submodules; don't modify dependencies.
    tree = stage / "bluepad32"
    shutil.copytree(src, tree, ignore=shutil.ignore_patterns(".git", "__pycache__", "build", "cmake-build-*"))
    # Current Bluepad32 BTstack renamed HIDS Client to HIDS Host. The Pico SDK
    # CMake target still names the older client paths, so provide aliases in the
    # staged dependency copy while compiling the current host implementation.
    btstack = tree / "external/btstack"
    hids_dir = btstack / "src/ble/gatt-service"
    if not (hids_dir / "hids_client.c").exists():
        shutil.copy2(hids_dir / "hids_host.c", hids_dir / "hids_client.c")
        shutil.copy2(hids_dir / "hids_host.h", hids_dir / "hids_client.h")
    # Pairing mode must change allowlist enforcement for this boot only. The
    # upstream setter persists its value, so add a runtime-only setter to stage.
    allowlist_c = tree / "src/components/bluepad32/bt/uni_bt_allowlist.c"
    allowlist_h = tree / "src/components/bluepad32/include/bt/uni_bt_allowlist.h"
    c_text = allowlist_c.read_text()
    h_text = allowlist_h.read_text()
    if "uni_bt_allowlist_set_enabled_runtime" not in c_text:
        marker = "void uni_bt_allowlist_init(void) {"
        if marker not in c_text:
            raise SystemExit("Bluepad32 allowlist implementation changed; inspect runtime pairing integration")
        c_text = c_text.replace(marker, "void uni_bt_allowlist_set_enabled_runtime(bool enabled) {\n    enforced = enabled;\n}\n\n" + marker)
        allowlist_c.write_text(c_text)
    if "uni_bt_allowlist_set_enabled_runtime" not in h_text:
        marker = "void uni_bt_allowlist_set_enabled(bool enabled);"
        if marker not in h_text:
            raise SystemExit("Bluepad32 allowlist API changed; inspect runtime pairing integration")
        h_text = h_text.replace(marker, marker + "\nvoid uni_bt_allowlist_set_enabled_runtime(bool enabled);")
        allowlist_h.write_text(h_text)
    example = tree / "examples/pico_w"
    custom = example / "wii_pico_hid"
    shutil.copytree(ROOT / "firmware", custom)
    shutil.copy2(custom / "my_platform.c", example / "src/my_platform.c")
    cmake = example / "CMakeLists.txt"
    original = cmake.read_text()
    if TARGET not in original:
        raise SystemExit(f"Bluepad32 example target changed; inspect {cmake}")
    cmake.write_text(original + f"""
# Wii Pico HID: take ownership of native USB. Do not link USB CDC stdio.
pico_enable_stdio_usb({TARGET} 0)
pico_enable_stdio_uart({TARGET} 1)
target_include_directories({TARGET} BEFORE PRIVATE
    "${{CMAKE_CURRENT_SOURCE_DIR}}/wii_pico_hid")
target_sources({TARGET} PRIVATE
    "${{CMAKE_CURRENT_SOURCE_DIR}}/wii_pico_hid/adapter.c"
    "${{CMAKE_CURRENT_SOURCE_DIR}}/wii_pico_hid/usb_device.c")
set_property(TARGET {TARGET} APPEND PROPERTY LINK_LIBRARIES tinyusb_device tinyusb_board)
""")
    out = stage / "cmake-build"
    run(["cmake", "-S", str(example), "-B", str(out),
         f"-DPICO_BOARD={args.board}", f"-DPICO_SDK_PATH={sdk}",
         f"-DPICO_BTSTACK_PATH={tree / 'external/btstack'}",
         f"-DBTSTACK_ROOT={tree / 'external/btstack'}",
         "-DCMAKE_BUILD_TYPE=Release"])
    run(["cmake", "--build", str(out), "--parallel", str(args.jobs)])
    uf2s = list(out.rglob(f"{TARGET}.uf2"))
    if len(uf2s) != 1:
        raise SystemExit(f"expected exactly one {TARGET}.uf2, got {len(uf2s)}")
    result = builds / f"wii-pico-hid-{args.board}.uf2"
    shutil.copy2(uf2s[0], result)
    print("UF2:", result)
    for name, path in (("Bluepad32", src), ("Pico SDK", sdk)):
        try:
            rev = subprocess.check_output(["git", "-C", str(path), "rev-parse", "HEAD"], text=True).strip()
            print(f"{name} revision: {rev}")
        except (OSError, subprocess.CalledProcessError):
            print(f"{name}: revision unavailable")
if __name__ == "__main__":
    main()
