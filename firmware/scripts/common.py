"""Shared helpers for setup.py and build.py (macOS, Linux and Windows)."""
import hashlib
import os
import re
import shutil
import stat
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# Toolchain location. Defaults to <firmware>/.tools, overridable with PS5_ADAPTER_TOOLS.
# On Windows the toolchain path must be pure ASCII (no spaces, no accents): the GCC
# driver passes its own library paths to ld unquoted, and the ARM binutils mangle
# non-ASCII paths, so e.g. C:\Users\Cédric\... breaks every link step.
# Use PS5_ADAPTER_TOOLS to point at an ASCII path (e.g. C:\ps5-tools).
TOOLS = Path(os.environ.get("PS5_ADAPTER_TOOLS", str(ROOT / ".tools")))
WINDOWS = os.name == "nt"
EXE = ".exe" if WINDOWS else ""

VENV = ROOT / ".venv"
VENV_BIN = VENV / ("Scripts" if WINDOWS else "bin")
VENV_PY = VENV_BIN / ("python" + EXE)
CMAKE = VENV_BIN / ("cmake" + EXE)
CTEST = VENV_BIN / ("ctest" + EXE)

ARM_DIR = TOOLS / "arm-gnu-toolchain"
ARM_BIN = ARM_DIR / "bin"
ARM_GCC = ARM_BIN / ("arm-none-eabi-gcc" + EXE)
ARM_SIZE = ARM_BIN / ("arm-none-eabi-size" + EXE)

PICOTOOL_PREFIX = TOOLS / "picotool"
PICOTOOL = PICOTOOL_PREFIX / "picotool" / ("picotool" + EXE)

# Keep our messages in order with the output of the tools we run.
sys.stdout.reconfigure(line_buffering=True)


def py_hint(script):
    """How to run one of the project's scripts on this OS."""
    if WINDOWS:
        return "py %s" % script.replace("/", "\\")
    return "python3 %s" % script


def log(msg):
    print("\n== %s" % msg)


def die(msg):
    print("ERROR: %s" % msg, file=sys.stderr, flush=True)
    sys.exit(1)


def run(cmd, quiet=False, cwd=None):
    """Runs a command; stops the script with its exit code if it fails."""
    cmd = [str(c) for c in cmd]
    try:
        r = subprocess.run(cmd, cwd=cwd, stdout=subprocess.DEVNULL if quiet else None)
    except OSError as ex:
        die("cannot run %s: %s" % (cmd[0], ex))
    if r.returncode != 0:
        die("command failed (exit %d): %s" % (r.returncode, " ".join(cmd)))


def first_line(cmd, cwd=None):
    out = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True).stdout
    return out.splitlines()[0] if out.strip() else ""


def prepend_path(*dirs):
    os.environ["PATH"] = os.pathsep.join([str(d) for d in dirs] + [os.environ.get("PATH", "")])


def long_path(p):
    """Absolute path that also works beyond 260 characters on Windows."""
    p = os.path.abspath(str(p))
    if WINDOWS and not p.startswith("\\\\?\\"):
        return "\\\\?\\" + p
    return p


def rmtree(path):
    """rm -rf. On Windows git's pack files are read-only, so clear that flag and retry."""
    path = Path(path)
    if not path.exists() and not path.is_symlink():
        return

    def retry(func, p, _exc):
        os.chmod(p, stat.S_IWRITE)
        func(p)

    if sys.version_info >= (3, 12):
        shutil.rmtree(long_path(path), onexc=retry)
    else:
        shutil.rmtree(long_path(path), onerror=retry)


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def sums_line(path):
    """One line in the format of `shasum -a 256` (two spaces, file name only)."""
    return "%s  %s\n" % (sha256(path), Path(path).name)


def write_text(path, text):
    """Writes with LF line endings on every OS."""
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def read_version():
    """FW_VERSION_MAJOR.MINOR.PATCH from firmware/src/main.c, in file order."""
    src = (ROOT / "src" / "main.c").read_text(encoding="utf-8", errors="replace")
    parts = re.findall(r"^#define FW_VERSION_(?:MAJOR|MINOR|PATCH) +(\S+)", src, re.M)
    if not parts:
        die("cannot read FW_VERSION from firmware/src/main.c")
    return ".".join(parts)


def read_deps():
    """deps.lock entries as (name, url, commit, notes)."""
    out = []
    for line in (ROOT / "deps.lock").read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        parts = line.split(None, 3)
        out.append((parts[0], parts[1], parts[2], parts[3].strip() if len(parts) > 3 else ""))
    return out
