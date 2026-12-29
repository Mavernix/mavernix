"""Session-scoped font rendering presets (stock and Clearstem).

    python font_rendering.py MODE [FONTCONFIG_FILE]

Prints shell lines (`export NAME='...'` or `unset NAME`) that configure
FreeType, Cairo, GTK4, Qt Quick, and Fontconfig for the chosen rendering mode.
Empty values restore `DESKTOP_BEFORE_<NAME>` when present in the environment,
matching `configure-desktop`'s `environment_line()` helper.
"""

import os
import shlex
import sys

MODES = ("stock", "clearstem", "oled", "accurate", "hidpi")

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


def main(argv):
    if len(argv) not in (1, 2):
        sys.exit("usage: font_rendering.py MODE [FONTCONFIG_FILE]")
    mode = argv[0]
    fontconfig_file = argv[1] if len(argv) == 2 else ""
    print("\n".join(environment_lines(mode, fontconfig_file)))


if __name__ == "__main__":
    main(sys.argv[1:])
