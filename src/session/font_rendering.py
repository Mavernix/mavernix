"""Session-scoped font rendering presets (stock and Clearstem).

    python font_rendering.py MODE [FONTCONFIG_FILE]

Prints shell lines (`export NAME='...'` or `unset NAME`) that configure
FreeType, Cairo, GTK4, Qt Quick, and Fontconfig for the chosen rendering mode.
Empty values restore `DESKTOP_BEFORE_<NAME>` when present in the environment,
matching `configure-desktop`'s `environment_line()` helper.
"""

import functools
import mmap
import os
import shlex
import subprocess
import sys
from pathlib import Path

MODES = ("stock", "clearstem", "oled", "accurate", "hidpi")

CLEARSTEM_LIBRARIES = (
    ("freetype2-clearstem", "libfreetype.so", b"CLEARSTEM_DARKEN", True),
    ("cairo-clearstem", "libcairo.so", b"CLEARSTEM_CAIRO_GAMMA", True),
    ("gtk4-clearstem", "libgtk-4.so", b"CLEARSTEM_GTK_GAMMA", False),
)

_LIB_FALLBACK_DIRS = (
    Path("/usr/lib"),
    Path("/usr/lib64"),
    Path("/usr/lib/x86_64-linux-gnu"),
    Path("/usr/lib/aarch64-linux-gnu"),
)

ENV_NAMES = (
    "FONTCONFIG_FILE",
    "FREETYPE_PROPERTIES",
    "CLEARSTEM_MODE",
    "CLEARSTEM_DARKEN",
    "CLEARSTEM_FT_GAMMA",
    "CLEARSTEM_CAIRO_GAMMA",
    "CLEARSTEM_GTK_GAMMA",
    "QML_DISABLE_DISTANCEFIELD",
    "QT_SCALE_FACTOR_ROUNDING_POLICY",
)

FT_DARKEN_DEFAULT = (
    "cff:no-stem-darkening=0 type1:no-stem-darkening=0 t1cid:no-stem-darkening=0 "
    "autofitter:no-stem-darkening=0 truetype:no-stem-darkening=0 "
    "cff:darkening-parameters=500,325,1000,250,1667,200,2333,0 "
    "autofitter:darkening-parameters=500,325,1000,250,1667,200,2333,0 "
    "truetype:darkening-parameters=500,325,1000,250,1667,200,2333,0"
)
FT_DARKEN_HIDPI = (
    "cff:no-stem-darkening=0 type1:no-stem-darkening=0 t1cid:no-stem-darkening=0 "
    "autofitter:no-stem-darkening=0 truetype:no-stem-darkening=0 "
    "cff:darkening-parameters=500,250,1000,175,1667,125,2333,0 "
    "autofitter:darkening-parameters=500,250,1000,175,1667,125,2333,0 "
    "truetype:darkening-parameters=500,250,1000,175,1667,125,2333,0"
)
FT_DARKEN_OFF = (
    "cff:no-stem-darkening=1 type1:no-stem-darkening=1 t1cid:no-stem-darkening=1 "
    "autofitter:no-stem-darkening=1 truetype:no-stem-darkening=1"
)

_PRESETS = {
    "stock": {
        "FREETYPE_PROPERTIES": "",
        "CLEARSTEM_MODE": "",
        "CLEARSTEM_DARKEN": "",
        "CLEARSTEM_FT_GAMMA": "",
        "CLEARSTEM_CAIRO_GAMMA": "",
        "CLEARSTEM_GTK_GAMMA": "",
        "QML_DISABLE_DISTANCEFIELD": "",
        "QT_SCALE_FACTOR_ROUNDING_POLICY": "",
    },
    "clearstem": {
        "FREETYPE_PROPERTIES": FT_DARKEN_DEFAULT,
        "CLEARSTEM_MODE": "linear:1.8,0.25",
        "CLEARSTEM_DARKEN": "1.0",
        "CLEARSTEM_FT_GAMMA": "1.0",
        "CLEARSTEM_CAIRO_GAMMA": "linear:1.8,0.25",
        "CLEARSTEM_GTK_GAMMA": "linear:1.8,0.25",
        "QML_DISABLE_DISTANCEFIELD": "1",
        "QT_SCALE_FACTOR_ROUNDING_POLICY": "PassThrough",
    },
    "oled": {
        "FREETYPE_PROPERTIES": FT_DARKEN_DEFAULT,
        "CLEARSTEM_MODE": "oled",
        "CLEARSTEM_DARKEN": "1.0",
        "CLEARSTEM_FT_GAMMA": "1.0",
        "CLEARSTEM_CAIRO_GAMMA": "perceptual:1.45,0.90",
        "CLEARSTEM_GTK_GAMMA": "perceptual:1.45,0.90",
        "QML_DISABLE_DISTANCEFIELD": "1",
        "QT_SCALE_FACTOR_ROUNDING_POLICY": "PassThrough",
    },
    "accurate": {
        "FREETYPE_PROPERTIES": FT_DARKEN_OFF,
        "CLEARSTEM_MODE": "accurate",
        "CLEARSTEM_DARKEN": "0",
        "CLEARSTEM_FT_GAMMA": "1.0",
        "CLEARSTEM_CAIRO_GAMMA": "linear:srgb,0.0",
        "CLEARSTEM_GTK_GAMMA": "linear:srgb,0.0",
        "QML_DISABLE_DISTANCEFIELD": "1",
        "QT_SCALE_FACTOR_ROUNDING_POLICY": "PassThrough",
    },
    "hidpi": {
        "FREETYPE_PROPERTIES": FT_DARKEN_HIDPI,
        "CLEARSTEM_MODE": "perceptual:1.35,0.92",
        "CLEARSTEM_DARKEN": "0.6",
        "CLEARSTEM_FT_GAMMA": "1.0",
        "CLEARSTEM_CAIRO_GAMMA": "perceptual:1.35,0.92",
        "CLEARSTEM_GTK_GAMMA": "perceptual:1.35,0.92",
        "QML_DISABLE_DISTANCEFIELD": "1",
        "QT_SCALE_FACTOR_ROUNDING_POLICY": "PassThrough",
    },
}


def normalize_mode(value):
    """Returns `value` if it is a known rendering mode, else 'stock'."""
    return value if value in MODES else "stock"


def preset_env(mode, fontconfig_file=""):
    """Returns the environment mapping for `mode` covering every name in ENV_NAMES."""
    chosen = normalize_mode(mode)
    values = {"FONTCONFIG_FILE": fontconfig_file or ""}
    values.update(_PRESETS[chosen])
    return {name: values[name] for name in ENV_NAMES}


def environment_lines(mode, fontconfig_file="", before=None):
    """Shell export/unset lines matching configure-desktop's environment_line()."""
    if before is None:
        before = os.environ
    lines = []
    for name, value in preset_env(mode, fontconfig_file).items():
        if value:
            lines.append(f"export {name}={shlex.quote(value)}")
        elif f"DESKTOP_BEFORE_{name}" in before:
            lines.append(f"export {name}={shlex.quote(before[f'DESKTOP_BEFORE_{name}'])}")
        else:
            lines.append(f"unset {name}")
    return lines


@functools.cache
def _ldconfig_map():
    """Maps shared library soname prefixes to resolved file paths from ldconfig."""
    try:
        result = subprocess.run(["ldconfig", "-p"], capture_output=True, text=True, timeout=5)
    except (OSError, subprocess.TimeoutExpired):
        return {}
    if result.returncode != 0:
        return {}
    found = {}
    for line in result.stdout.splitlines():
        if "=>" not in line:
            continue
        left, _, right = line.partition("=>")
        name = left.strip().split()[0]
        path = right.strip()
        if path and name not in found:
            found[name] = Path(path)
    return found


def _find_shared_library(soname):
    """Finds the installed path for `soname` (e.g. 'libfreetype.so'), or None."""
    for name, path in _ldconfig_map().items():
        if name == soname or name.startswith(soname + "."):
            if path.is_file():
                return path
    for folder in _LIB_FALLBACK_DIRS:
        candidate = folder / soname
        if candidate.is_file():
            return candidate
        for match in sorted(folder.glob(f"{soname}.*")):
            if match.is_file():
                return match
    return None


def _binary_contains(path, marker):
    """Returns True if binary file `path` contains byte string `marker`."""
    try:
        with open(path, "rb") as handle:
            with mmap.mmap(handle.fileno(), 0, access=mmap.ACCESS_READ) as mapped:
                return mapped.find(marker) != -1
    except (OSError, ValueError):
        return False


def missing_clearstem_packages(required_only=False):
    """Returns Clearstem package names whose patched libraries are not installed."""
    override = os.environ.get("MAVERNIX_CLEARSTEM_AVAILABLE")
    if override is not None:
        normalized = override.strip().lower()
        if normalized in ("1", "true", "yes"):
            return []
        if normalized in ("0", "false", "no"):
            return [pkg for pkg, _, _, required in CLEARSTEM_LIBRARIES if not required_only or required]
    missing = []
    for pkg, soname, marker, required in CLEARSTEM_LIBRARIES:
        if required_only and not required:
            continue
        lib = _find_shared_library(soname)
        if lib is None or not _binary_contains(lib, marker):
            missing.append(pkg)
    return missing


def clearstem_missing_reason():
    """Returns a user-facing message if required Clearstem packages are missing."""
    if not missing_clearstem_packages(required_only=True):
        return ""
    all_missing = missing_clearstem_packages(required_only=False)
    return f"Requires optional Clearstem packages ({', '.join(all_missing)}), which are not installed."


def main(argv):
    if len(argv) not in (1, 2):
        sys.exit("usage: font_rendering.py MODE [FONTCONFIG_FILE]")
    mode = normalize_mode(argv[0])
    fontconfig_file = argv[1] if len(argv) == 2 else ""
    if mode != "stock":
        reason = clearstem_missing_reason()
        if reason:
            print(f"font_rendering: {reason} Falling back to stock.", file=sys.stderr)
            mode = "stock"
    print("\n".join(environment_lines(mode, fontconfig_file)))


if __name__ == "__main__":
    main(sys.argv[1:])
