#!/usr/bin/env python3
"""Builds all firmware variants, runs the host tests and writes dist/ with checksums.
  dist/ps5-adapter-console-<ver>.uf2         for the PS5, force feedback on (capped)
  dist/ps5-adapter-console-noffb-<ver>.uf2   for the PS5, no torque to the wheelbase
  dist/ps5-adapter-bench-<ver>.uf2           PC bench only (adds a CDC diagnostics port)
  dist/ps5-adapter-gpro-<ver>.uf2     for the PS5: Logitech G PRO with TRUEFORCE

Run scripts/setup.py first. Works on macOS, Linux and Windows:
  macOS/Linux:  python3 scripts/build.py
  Windows:      py scripts\\build.py
On Windows the host tests and the SDK's host tools are built with the MinGW-w64 GCC found
on PATH ('gcc'/'g++'); set CC/CXX to use another one.
"""
import datetime
import os
import platform
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pathlib import Path  # noqa: E402

from common import (ARM_BIN, ARM_DIR, ARM_GCC, ARM_SIZE, CMAKE, CTEST, EXE, ROOT, TOOLS,  # noqa: E402
                    VENV_BIN, VENV_PY, WINDOWS, die, first_line, py_hint, read_deps, read_version,
                    rmtree, run, sums_line, write_text)

# Build tree location. Defaults to <firmware>/build, overridable with PS5_ADAPTER_BUILD.
# On Windows keep it on a pure-ASCII path: the ARM binutils (ld/objdump/nm) cannot open
# files whose path contains non-ASCII characters (e.g. accented usernames).
BUILD = Path(os.environ.get("PS5_ADAPTER_BUILD", str(ROOT / "build")))

VARIANTS = [  # build target -> dist name
    ("ps5_adapter_console", "ps5-adapter-console"),
    ("ps5_adapter_console_noffb", "ps5-adapter-console-noffb"),
    ("ps5_adapter_bench", "ps5-adapter-bench"),
    ("ps5_adapter_gpro", "ps5-adapter-gpro"),
]
ELF_KEPT = ("ps5_adapter_console", "ps5_adapter_bench")


def same_path(a, b):
    return os.path.normcase(os.path.realpath(a)) == os.path.normcase(os.path.realpath(b))


def fresh_if_moved(build_dir, src_dir):
    """CMake build trees remember absolute paths: start fresh if the project was moved."""
    cache = build_dir / "CMakeCache.txt"
    if not cache.is_file():
        return
    for line in cache.read_text(errors="replace").splitlines():
        if line.startswith("CMAKE_HOME_DIRECTORY:INTERNAL="):
            if same_path(line.split("=", 1)[1], src_dir):
                return
            break
    print("build tree %s is from another location: removing it" % build_dir)
    rmtree(build_dir)


def main():
    if not ARM_GCC.exists() or not CMAKE.exists():
        die("run %s first" % py_hint("scripts/setup.py"))
    os.environ["PATH"] = os.pathsep.join([str(VENV_BIN), str(ARM_BIN), os.environ.get("PATH", "")])
    if WINDOWS:
        # Host compiler for the tests and the SDK's host tools (pioasm), unless the user chose one.
        # Prefer a MinGW-w64 bundled under the toolchain directory when present.
        for cand in (TOOLS / "mingw64" / "mingw64" / "bin", TOOLS / "mingw64" / "bin"):
            if (cand / ("g++" + EXE)).exists():
                os.environ["PATH"] = str(cand) + os.pathsep + os.environ["PATH"]
                break
        os.environ.setdefault("CC", "gcc")
        os.environ.setdefault("CXX", "g++")
    ver = read_version()
    build = BUILD

    fresh_if_moved(build / "tests", ROOT.parent / "tests")
    fresh_if_moved(build / "firmware", ROOT)

    print("== host tests")
    # CMake values use forward slashes: backslashes would be read as escapes on Windows.
    run([CMAKE, "-S", ROOT.parent / "tests", "-B", build / "tests", "-G", "Ninja",
         "-DPython3_EXECUTABLE=%s" % VENV_PY.as_posix()], quiet=True)
    run([CMAKE, "--build", build / "tests"])
    run([CTEST, "--test-dir", build / "tests", "--output-on-failure"])

    print("== firmware %s" % ver)
    run([CMAKE, "-S", ROOT, "-B", build / "firmware", "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
         "-DPICO_TOOLCHAIN_PATH=%s" % ARM_DIR.as_posix()], quiet=True)
    run([CMAKE, "--build", build / "firmware"])

    dist = ROOT / "dist"
    elf_dir = build / "elf"
    dist.mkdir(exist_ok=True)
    elf_dir.mkdir(parents=True, exist_ok=True)
    for p in list(dist.glob("*.uf2")) + list(dist.glob("*.elf")) + [dist / "SHA256SUMS", dist / "BUILDINFO.txt"]:
        if p.exists():
            p.unlink()
    for target, name in VARIANTS:
        shutil.copyfile(build / "firmware" / (target + ".uf2"), dist / ("%s-%s.uf2" % (name, ver)))
    # ELFs (debug symbols) stay in build/: their debug info contains local absolute paths.
    for target, name in VARIANTS:
        if target in ELF_KEPT:
            shutil.copyfile(build / "firmware" / (target + ".elf"), elf_dir / ("%s-%s.elf" % (name, ver)))
    write_text(dist / "SHA256SUMS", "".join(sums_line(p) for p in sorted(dist.glob("*.uf2"))))

    sizes = subprocess.run([str(ARM_SIZE)] + ["%s.elf" % t for t, _ in VARIANTS], cwd=str(build / "firmware"),
                           capture_output=True, text=True)
    if sizes.returncode != 0:
        die("arm-none-eabi-size failed: %s" % sizes.stderr.strip())
    info = [
        "version        %s" % ver,
        "built          %s" % datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "host           %s %s" % (platform.system(), platform.machine()),
        "compiler       %s" % first_line([ARM_GCC, "--version"]),
        "cmake          %s" % first_line([CMAKE, "--version"]),
    ]
    info += ["%-14s %s %s" % (name, commit, notes) for name, _url, commit, notes in read_deps()]
    info += [""]
    write_text(dist / "BUILDINFO.txt", "\n".join(info) + "\n" + sizes.stdout)

    print("== dist")
    print((dist / "SHA256SUMS").read_text(), end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
