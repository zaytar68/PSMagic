#!/usr/bin/env python3
"""Read the adapter's flash log over USB in BOOTSEL mode and decode it (macOS, Linux, Windows).

1. Unplug the adapter from the PS5.
2. Hold the board's BOOT button, plug the USB-C cable into this computer,
   release BOOTSEL (the RP2350 drive appears). The firmware does NOT run in this
   mode, so the PS5 session's log is read exactly as it was written.
3. Run this script:
     macOS/Linux:  firmware/.venv/bin/python host-tools/pull_log.py
     Windows:      firmware\\.venv\\Scripts\\python host-tools\\pull_log.py
   Other arguments are passed to adapter_log.py, e.g. --all or --boot N.

picotool: --picotool PATH, else the one under PS5_ADAPTER_TOOLS (e.g. C:/ps5-tools),
else C:/ps5-tools, else the one installed by scripts/setup.py, else 'picotool' on PATH.
Windows: if picotool finds no device, install the WinUSB driver for "RP2 Boot (Interface 1)"
with Zadig (https://zadig.akeo.ie), then retry.
"""
import argparse
import os
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import adapter_log  # noqa: E402

BUNDLED = os.path.join(ROOT, "firmware", ".tools", "picotool", "picotool", "picotool" + (".exe" if os.name == "nt" else ""))


def find_picotool(arg):
    if arg:
        return arg
    if os.path.isfile(BUNDLED):
        return BUNDLED
    # Toolchain directory, same layout as firmware/scripts/common.py (PICOTOOL_PREFIX).
    # Tolerate stray quotes/whitespace in the env var (setx mishaps store "C:\ps5-tools").
    tools = (os.environ.get("PS5_ADAPTER_TOOLS") or "").strip().strip('"').strip("'")
    if tools:
        cand = os.path.join(tools, "picotool", "picotool", "picotool" + (".exe" if os.name == "nt" else ""))
        if os.path.isfile(cand):
            return cand
    # Fallback for shells opened before PS5_ADAPTER_TOOLS was set (setx only affects
    # new shells). Same documented toolchain location as firmware/scripts/common.py.
    cand = os.path.join("C:/ps5-tools", "picotool", "picotool", "picotool" + (".exe" if os.name == "nt" else ""))
    if os.path.isfile(cand):
        return cand
    return shutil.which("picotool")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--picotool", metavar="PATH", help="picotool executable to use")
    args, rest = ap.parse_known_args(argv)
    picotool = find_picotool(args.picotool)
    if not picotool:
        print("picotool not found: run scripts/setup.py, or pass --picotool PATH")
        return 2
    logs = os.path.join(ROOT, "logs")
    os.makedirs(logs, exist_ok=True)
    out = os.path.join(logs, "flashlog-%s.bin" % time.strftime("%Y%m%d-%H%M%S"))

    # Log region: last 1 MiB of flash (DIAG_FLASH_REGION_OFFSET), XIP address 0x10100000.
    try:
        rc = subprocess.run([picotool, "save", "-r", "0x10100000", "0x10200000", out]).returncode
    except OSError as ex:
        print("cannot run %s: %s" % (picotool, ex))
        return 2
    if rc != 0:
        print("\npicotool could not read the log. Is the Pico in BOOTSEL mode (RP2350 drive visible)?")
        if os.name == "nt":
            print("On Windows picotool needs the WinUSB driver for \"RP2 Boot (Interface 1)\": install it")
            print("once with Zadig (https://zadig.akeo.ie), then retry.")
        return 1
    print("saved %s" % out)
    rc = adapter_log.main([out, "--descriptors", os.path.join(logs, "descriptors")] + rest)
    print()
    print("The Pico is still in BOOTSEL mode. Reboot it into the firmware with:")
    print('  "%s" reboot' % picotool)
    return rc


if __name__ == "__main__":
    sys.exit(main())
