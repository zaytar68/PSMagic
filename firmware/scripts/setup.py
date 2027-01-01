#!/usr/bin/env python3
"""Reproducible development setup for the PS5 wheel adapter (macOS, Linux, Windows).

Installs everything under the project directory:
  .tools/arm-gnu-toolchain   Arm GNU Toolchain 14.2.Rel1 (SHA-256 verified)
  .venv/                     Python venv with pinned cmake, ninja, hidapi, pyserial, cryptography
  deps/<name>                Source dependencies at the exact commits in deps.lock
  .tools/picotool            picotool 2.3.1 (UF2 conversion, BOOTSEL readout). macOS/Linux:
                             built from the pinned source. Windows: Raspberry Pi's official
                             build of the same release (SHA-256 verified), libusb included.

System prerequisites (not installed by this script):
  macOS:    Xcode Command Line Tools (clang, git), Homebrew packages: libusb pkgconf
  Linux:    build-essential git curl python3-venv libusb-1.0-0-dev pkg-config
  Windows:  Git for Windows, Python 3, MinGW-w64 GCC on PATH (host tests, SDK host tools),
            e.g. `winget install BrechtSanders.WinLibs.POSIX.UCRT`

Run it with the Python that should own the venv:
  macOS/Linux:  python3 scripts/setup.py
  Windows:      py scripts\\setup.py
"""
import os
import platform
import shutil
import subprocess
import sys
import urllib.request
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import (ARM_DIR, ARM_GCC, CMAKE, PICOTOOL, PICOTOOL_PREFIX, ROOT, TOOLS, VENV,  # noqa: E402
                    VENV_BIN, VENV_PY, WINDOWS, die, first_line, log, long_path, prepend_path, py_hint,
                    read_deps, rmtree, run, sha256)

ARM_VER = "14.2.rel1"
# (platform.system(), platform.machine()) -> (host part of the archive name, suffix, SHA-256).
# Checksums from Arm's <archive>.sha256asc files.
ARM_HOSTS = {
    ("Darwin", "arm64"): ("darwin-arm64", ".tar.xz",
                          "c7c78ffab9bebfce91d99d3c24da6bf4b81c01e16cf551eb2ff9f25b9e0a3818"),
    ("Darwin", "x86_64"): ("darwin-x86_64", ".tar.xz",
                           "2d9e717dd4f7751d18936ae1365d25916534105ebcb7583039eff1092b824505"),
    ("Linux", "x86_64"): ("x86_64", ".tar.xz",
                          "62a63b981fe391a9cbad7ef51b17e49aeaa3e7b0d029b36ca1e9c3b2a9b78823"),
    ("Linux", "aarch64"): ("aarch64", ".tar.xz",
                           "87330bab085dd8749d4ed0ad633674b9dc48b237b61069e3b481abd364d0a684"),
    ("Windows", "AMD64"): ("mingw-w64-x86_64", ".zip",
                           "f074615953f76036e9a51b87f6577fdb4ed8e77d3322a6f68214e92e7859888f"),
}

# Windows only: official picotool build for tag 2.3.1 (the commit pinned in deps.lock).
# Checksum as published by GitHub for the release asset.
PICOTOOL_WIN_URL = ("https://github.com/raspberrypi/pico-sdk-tools/releases/download/"
                    "v2.3.1-0/picotool-2.3.1-x64-win.zip")
PICOTOOL_WIN_SHA = "68730be0813f8f35be2cca147cf7f1572662d5dcf0f5ba468e02a6dd9e85db2b"


def download(url, dest):
    """curl when available (macOS/Linux, and Windows 10+ ships curl.exe), else urllib."""
    curl = shutil.which("curl.exe" if WINDOWS else "curl")
    if curl:
        run([curl, "-fL", "--retry", "3", "-o", dest, url])
        return
    try:
        with urllib.request.urlopen(url) as r, open(dest, "wb") as f:
            shutil.copyfileobj(r, f, 1 << 20)
    except OSError as ex:
        die("download failed: %s (%s)" % (url, ex))


def verified_download(url, dest, want_sha, what):
    download(url, dest)
    got = sha256(dest)
    if got != want_sha:
        os.remove(dest)
        die("%s checksum mismatch: got %s, expected %s" % (what, got, want_sha))
    print("%s: OK (sha256 %s)" % (os.path.basename(str(dest)), got))


def extract_zip(archive, dest, strip_single_top):
    """Extracts a zip. With strip_single_top, a single top-level folder in the archive is
    dropped, the way the .tar.xz toolchain's folder is renamed to arm-gnu-toolchain."""
    with zipfile.ZipFile(archive) as z:
        infos = z.infolist()
        tops = {i.filename.split("/", 1)[0] for i in infos}
        strip = strip_single_top and len(tops) == 1 and all("/" in i.filename for i in infos)
        base = long_path(dest)
        for info in infos:
            rel = info.filename.split("/", 1)[1] if strip else info.filename
            parts = [p for p in rel.split("/") if p]
            if not parts:
                continue
            if rel.startswith("/") or ".." in parts or ":" in parts[0]:
                die("unsafe path in %s: %s" % (archive, info.filename))
            target = os.path.join(base, *parts)
            if info.is_dir():
                os.makedirs(target, exist_ok=True)
                continue
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with z.open(info) as src, open(target, "wb") as dst:
                shutil.copyfileobj(src, dst, 1 << 20)
            if not WINDOWS and (info.external_attr >> 16) & 0o111:
                os.chmod(target, 0o755)


def check_prerequisites(system):
    log("Checking system prerequisites (%s %s)" % (system, platform.machine()))
    need = ["git"] + (["gcc", "g++"] if WINDOWS else ["tar", "cc", "c++"])
    for t in need:
        if not shutil.which(t):
            if WINDOWS and t in ("gcc", "g++"):
                die("missing '%s': install MinGW-w64 GCC and put its bin folder on PATH, e.g.\n"
                    "  winget install BrechtSanders.WinLibs.POSIX.UCRT\n"
                    "then open a new terminal." % t)
            die("missing '%s'" % t)
    if WINDOWS:
        target = first_line(["gcc", "-dumpmachine"])
        print("host compiler: %s (%s, %s)" % (shutil.which("gcc"), first_line(["gcc", "--version"]), target))
        if "mingw" not in target:
            die("'gcc' on PATH targets %s, not native Windows (MinGW-w64). Put a MinGW-w64 GCC first "
                "on PATH or set CC/CXX." % (target or "?"))
        return
    if system == "Darwin" and shutil.which("brew"):
        # Prefer Homebrew's libusb even if another pkg-config (e.g. MacPorts) is first on PATH.
        prefix = first_line(["brew", "--prefix"])
        old = os.environ.get("PKG_CONFIG_PATH")
        os.environ["PKG_CONFIG_PATH"] = prefix + "/lib/pkgconfig" + (":" + old if old else "")
    ok = shutil.which("pkg-config") and subprocess.run(
        ["pkg-config", "--exists", "libusb-1.0"], stderr=subprocess.DEVNULL).returncode == 0
    if not ok:
        if system == "Darwin":
            die("libusb-1.0 not found. Install with: brew install libusb pkgconf")
        die("libusb-1.0 dev package not found (apt install libusb-1.0-0-dev pkg-config)")


def install_arm_toolchain(system):
    host = ARM_HOSTS.get((system, platform.machine()))
    if not host:
        die("unsupported host %s-%s" % (system, platform.machine()))
    arm_host, suffix, arm_sha = host
    name = "arm-gnu-toolchain-%s-%s-arm-none-eabi" % (ARM_VER, arm_host)
    if not ARM_GCC.exists():
        log("Downloading %s" % name)
        archive = TOOLS / (name + suffix)
        verified_download("https://developer.arm.com/-/media/Files/downloads/gnu/%s/binrel/%s%s"
                          % (ARM_VER, name, suffix), archive, arm_sha, "toolchain")
        rmtree(ARM_DIR)
        rmtree(TOOLS / name)
        if suffix == ".zip":
            extract_zip(archive, ARM_DIR, strip_single_top=True)
        else:
            run(["tar", "-xJf", archive, "-C", TOOLS])
            (TOOLS / name).rename(ARM_DIR)
        archive.unlink()
        if not ARM_GCC.exists():
            die("toolchain unpacked but %s is missing" % ARM_GCC)
    print(first_line([ARM_GCC, "--version"]))


def install_venv():
    # A venv is not relocatable (its scripts hard-code its path): recreate it after a move.
    if VENV_PY.exists():
        try:
            moved = subprocess.run([str(CMAKE), "--version"], stdout=subprocess.DEVNULL,
                                   stderr=subprocess.DEVNULL).returncode != 0
        except OSError:
            moved = True
        if moved:
            log("Python venv belongs to another location: recreating")
            rmtree(VENV)
    if not VENV_PY.exists():
        log("Creating Python venv")
        run([sys.executable, "-m", "venv", VENV])
    log("Installing pinned Python packages")
    run([VENV_PY, "-m", "pip", "install", "--quiet", "--upgrade", "pip"])
    run([VENV_PY, "-m", "pip", "install", "--quiet", "-r", ROOT / "requirements.txt"])
    print(first_line([CMAKE, "--version"]))


def git_head(d):
    r = subprocess.run(["git", "-C", str(d), "rev-parse", "HEAD"], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ""


def fetch_deps():
    log("Fetching source dependencies from deps.lock")
    for name, url, commit, _notes in read_deps():
        d = ROOT / "deps" / name
        if (d / ".git").is_dir() and git_head(d) == commit:
            print("  %s @ %s (present)" % (name, commit[:12]))
            continue
        rmtree(d)
        run(["git", "init", "-q", d])
        # Check out the same bytes as upstream on every OS: no CRLF conversion, even with a
        # global core.autocrlf=true (the default of Git for Windows).
        run(["git", "-C", d, "config", "core.autocrlf", "false"])
        run(["git", "-C", d, "config", "core.eol", "lf"])
        if WINDOWS:
            run(["git", "-C", d, "config", "core.longpaths", "true"])
        run(["git", "-C", d, "remote", "add", "origin", url])
        run(["git", "-C", d, "fetch", "-q", "--depth", "1", "origin", commit])
        run(["git", "-C", d, "-c", "advice.detachedHead=false", "checkout", "-q", "FETCH_HEAD"])
        if git_head(d) != commit:
            die("%s: checkout mismatch" % name)
        print("  %s @ %s (fetched)" % (name, commit[:12]))
    patch_tinyusb()


def patch_tinyusb():
    """Diagnostic hook used by src/main.c (one line per USB control request in the log)."""
    d = ROOT / "deps" / "tinyusb"
    if "tud_control_request_hook" in (d / "src" / "device" / "usbd.c").read_text(encoding="utf-8"):
        return
    run(["git", "-C", d, "apply", ROOT / "patches" / "tinyusb.patch"])
    print("  tinyusb: patches/tinyusb.patch applied")


def install_picotool():
    if PICOTOOL.exists():
        pass
    elif WINDOWS:
        log("Installing picotool 2.3.1 (Raspberry Pi's Windows build)")
        rmtree(PICOTOOL_PREFIX)
        PICOTOOL_PREFIX.mkdir(parents=True)
        archive = TOOLS / "picotool-2.3.1-x64-win.zip"
        verified_download(PICOTOOL_WIN_URL, archive, PICOTOOL_WIN_SHA, "picotool")
        extract_zip(archive, PICOTOOL_PREFIX, strip_single_top=False)  # -> picotool/picotool.exe
        archive.unlink()
    else:
        log("Building picotool from pinned source")
        build = ROOT / "build"
        rmtree(build / "picotool")
        build.mkdir(exist_ok=True)
        pt_log = build / "picotool-build.log"
        steps = [
            [CMAKE, "-S", ROOT / "deps" / "picotool", "-B", build / "picotool", "-G", "Ninja",
             "-DCMAKE_BUILD_TYPE=Release", "-DPICO_SDK_PATH=%s" % (ROOT / "deps" / "pico-sdk"),
             "-DPICOTOOL_FLAT_INSTALL=1", "-DCMAKE_INSTALL_PREFIX=%s" % PICOTOOL_PREFIX],
            [CMAKE, "--build", build / "picotool", "--parallel"],
            [CMAKE, "--install", build / "picotool"],
        ]
        with open(pt_log, "w") as f:
            failed = any(subprocess.run([str(c) for c in cmd], stdout=f, stderr=subprocess.STDOUT).returncode
                         for cmd in steps)
        if failed:
            with open(pt_log, errors="replace") as f:
                print("".join(f.readlines()[-30:]))
            die("picotool build failed (see %s)" % pt_log)
    if not PICOTOOL.exists():
        die("picotool missing after install: %s" % PICOTOOL)
    subprocess.run([str(PICOTOOL), "version"])


def main():
    system = platform.system()
    TOOLS.mkdir(exist_ok=True)
    (ROOT / "deps").mkdir(exist_ok=True)
    # Sub-builds (picotool, pico-sdk host tools) must find the pinned cmake/ninja.
    prepend_path(VENV_BIN)
    check_prerequisites(system)
    install_arm_toolchain(system)
    install_venv()
    fetch_deps()
    install_picotool()
    log("Setup complete. Next: %s" % py_hint("scripts/build.py"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
