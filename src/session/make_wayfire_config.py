"""Writes the compositor's configuration from a desktop config and its theme.

    python make_wayfire_config.py data/config/plain.toml OUTPUT.ini

Joins the config (behaviour and layout) and the theme (looks) into Wayfire's
one ini file. `--extra FILE` appends sections unchanged, `--extra-plugins`
adds plugin names (both for dev/run-in-container), and `--autostart
NAME=COMMAND` (repeatable) starts a program with the session.

The user's own Wayfire settings, in ~/.config/mavernix/wayfire.ini, come
last: Wayfire takes the last value given for an option, so they win.
"""

import argparse
import json
import os
import re
import shlex
import socket
import struct
import subprocess
import sys
import tomllib
from itertools import takewhile
from pathlib import Path

from features import load_features, without_switched_off
from paths import SESSION_DIR, SHELL_DIR
from themes import find_theme
from user_choices import borrowed_parts, load_desktop_config, settings_home, with_user_choices

# Plugins every session loads; the order has no meaning to Wayfire.
BASE_PLUGINS = [
    "move", "resize", "place", "grid", "wm-actions", "window-rules",
    # Ours (src/compositor/).
    "themed-decoration",
    # Blur is opt-in below, with a matcher limited to selected shell surfaces.
    "animate", "scale", "expo", "vswitch",
    "foreign-toplevel", "gtk-shell", "kde-appmenu", "session-lock",
    "autostart", "command",
    "idle",
    "fast-switcher",
    # The control socket the shell talks to.
    "ipc", "ipc-rules",
    # Ours (src/compositor/).
    "window-pictures",
    "snap-keys",
    "shared-edges",
    "reachable-title-bars",
    "shortcut-capture",
    "held-modifiers",
    "screen-edges",
    "screen-modes",
    "desktop-focus",
    "desktop-aside",
    "window-attention",
    "scroll-momentum",
    "game-keys",
    "x11-settings",
    "x11-windows",
]


OVERLAY_BLUR_SURFACES = (
    "desktop-menu",
    "desktop-search",
    "desktop-volume-display",
    "desktop-notifications",
    "desktop-banner",
    "desktop-folder",
    "desktop-program-switcher",
)

SIDEBAR_BLUR_SURFACES = (
    "mavernix-finder",
    "mavernix-mail",
    "mavernix-notes",
    "mavernix-itunes",
    "mavernix-preview",
    "mavernix-font-book",
    "mavernix-ical",
    "mavernix-app-store",
)


def blur_section(config, theme):
    """Opt-in background blur for named shell surfaces, never normal windows."""
    looks = {**theme.get("blur", {}), **config.get("blur", {})}
    dock_surface = "mavernix-dock-shelf" if config.get("dock", {}).get("window_reflections") else "mavernix-dock"
    # blur.panel and blur.dock say a surface can blur; the checkboxes in the
    # Dock & Menu Bar pane (blur.menu_bar, blur.dock_shelf, off at first)
    # switch it on.
    # Older imports have panel and dock true, which alone blurs nothing.
    wanted = {"panel": looks.get("menu_bar", False)
              and config.get("panel", {}).get("translucent_menu_bar", False),
              "dock": looks.get("dock_shelf", False)}
    surfaces = [name for key, name in (("panel", "desktop-panel"), ("dock", dock_surface))
                if looks.get(key, False) and wanted[key]]
    if looks.get("overlays", False):
        surfaces.extend(OVERLAY_BLUR_SURFACES)
    if looks.get("sidebars", looks.get("overlays", False)):
        surfaces.extend(SIDEBAR_BLUR_SURFACES)
    if not surfaces:
        return [], []
    matcher = " | ".join(f'app_id is "{name}"' for name in surfaces)
    method = looks.get("method", "kawase")
    if method not in ("kawase", "gaussian", "box", "bokeh"):
        fail("blur.method must be kawase, gaussian, box or bokeh")
    ranges = {"iterations": (0, 10, 2), "degrade": (1, 10, 3), "offset": (0, 25, 1.7),
              "saturation": (0, 3, 1.0), "alpha_threshold": (0.01, 1, 0.5),
              "alpha_exponent": (0.1, 10, 1.0)}
    values = {}
    for key, (smallest, largest, fallback) in ranges.items():
        value = looks.get(key, fallback)
        if isinstance(value, bool) or not isinstance(value, (int, float)) or not smallest <= value <= largest:
            fail(f"blur.{key} must be between {smallest} and {largest}")
        if key in ("iterations", "degrade") and not isinstance(value, int):
            fail(f"blur.{key} must be a whole number")
        values[key] = value
    return ["[blur]", f"blur_by_default = {matcher}", "toggle = none", f"method = {method}",
            f"{method}_iterations = {values['iterations']}", f"{method}_degrade = {values['degrade']}",
            f"{method}_offset = {values['offset']}", f"saturation = {values['saturation']}",
            f"alpha_threshold = {values['alpha_threshold']}",
            f"alpha_exponent = {values['alpha_exponent']}"], ["blur"]


def fail(message):
    sys.exit(f"make_wayfire_config: {message}")


def load_toml(path):
    try:
        with open(path, "rb") as file:
            return tomllib.load(file)
    except FileNotFoundError:
        fail(f"{path} does not exist")
    except tomllib.TOMLDecodeError as error:
        fail(f"{path}: {error}")


def decoration_section(config, theme_dir):
    window = config.get("window", {})
    side = window.get("button_side", "left")
    if side not in ("left", "right"):
        fail(f'window.button_side is "{side}"; it must be "left" or "right"')
    order = window.get("button_order", ["close", "minimize", "maximize"])
    double_click = window.get("title_double_click", "maximize")
    if double_click not in ("maximize", "minimize", "none"):
        fail(f'window.title_double_click is "{double_click}"; '
             'it must be "maximize", "minimize" or "none"')

    maximize_button = window.get("maximize_button", "maximize")
    if maximize_button not in ("maximize", "full_screen"):
        fail(f'window.maximize_button is "{maximize_button}"; it must be "maximize" or "full_screen"')

    # -1: the theme's own resize strip.
    resize_reach = int(window.get("resize_reach", -1))

    # Written as Wayfire window criteria ("app_id is ... | ..."), or "none".
    joined_apps = window.get("joined_tool_bar_apps", [])
    for app_id in joined_apps:
        if not isinstance(app_id, str) or '"' in app_id:
            fail(f"window.joined_tool_bar_apps holds {app_id!r}; it must list program ids as plain strings")
    joined_views = " | ".join(f'app_id is "{app_id}"' for app_id in joined_apps) or "none"

    style_apps = []
    for style, apps in window.get("style_apps", {}).items():
        for app_id in apps:
            if not isinstance(app_id, str) or any(sign in style + app_id for sign in ';="\n'):
                fail(f"window.style_apps.{style} holds {app_id!r}; it must list program ids as plain strings")
            style_apps.append(f"{style}={app_id}")

    return [
        "[themed-decoration]",
        f"theme = {theme_dir}",
        f"button_side = {side}",
        f"button_order = {' '.join(order)}",
        f"title_double_click = {double_click}",
        f"maximize_button = {maximize_button}",
        f"resize_grip = {resize_reach}",
        f"joined_views = {joined_views}",
        f"style_apps = {';'.join(style_apps)}",
    ]


# Theme curve names in Wayfire's terms; "ease-in" has no counterpart.
WAYFIRE_CURVES = {
    "linear": "linear",
    "ease-out": "circle",
    "ease-in-out": "sigmoid",
    "ease-in": "sigmoid",
}

# Minimise effects from our plugin; open/close effects from Wayfire's animate,
# and one ("pop") from our plugin.
OUR_MINIMIZE_KINDS = ("genie", "scale")
DEFAULT_MINIMIZE_DURATION_MS = {"genie": 500, "scale": 200}
WAYFIRE_WINDOW_KINDS = ("fade", "zoom")
OUR_WINDOW_KINDS = ("pop",)
# Theme name -> Wayfire grid plugin name, for maximise and tiling.
WAYFIRE_RESIZE_KINDS = {"blend": "crossfade", "none": "none"}


def animation_sections(theme, enabled=True, minimize_effect=None):
    """Sections for window animations, and the plugins they need.

    Returns (sections, plugins). An animation the theme does not mention is
    switched off: a theme never gets an effect it did not ask for. When
    ``enabled`` is false ([window] animations = false), only window open and
    close animations are switched off; minimize and resize animations remain
    controlled separately.
    """
    theme_animations = theme.get("animation", {})
    # Windows only. Wayfire's default also takes X11 menus ("x-or"), which
    # then pop in and out like windows while Wayland menus simply appear.
    animate = ["[animate]", 'enabled_for = type equals "toplevel"']
    sections = [animate]
    plugins = []

    minimize = theme_animations.get("minimize", {"kind": "none"})
    theme_kind = minimize.get("kind", "none")
    kind = minimize_effect if minimize_effect is not None else theme_kind
    if kind in OUR_MINIMIZE_KINDS:
        plugins.append("themed-minimize")
        duration_ms = (
            minimize["duration_ms"]
            if kind == theme_kind and "duration_ms" in minimize
            else minimize.get(f"{kind}_duration_ms", DEFAULT_MINIMIZE_DURATION_MS[kind])
        )
        # These effects ease themselves, so their clock must run linearly.
        sections.append([
            "[themed-minimize]",
            f"{kind}_duration = {duration_ms}ms linear",
        ])
    elif kind != "none":
        fail(f'animation.minimize.kind is "{kind}"; it must be one of '
             f'{", ".join(OUR_MINIMIZE_KINDS)} or "none"')
    animate.append(f"minimize_animation = {kind}")

    # Open/close animations are toggled by [window] animations.
    open_close = theme_animations if enabled else {}
    # Wayfire has one duration per kind of effect, shared by opening and closing.
    durations = {}
    for name, option in (("window_open", "open_animation"), ("window_close", "close_animation")):
        animation = open_close.get(name, {"kind": "none"})
        kind = animation.get("kind", "none")
        if kind not in WAYFIRE_WINDOW_KINDS + OUR_WINDOW_KINDS + ("none",):
            fail(f'animation.{name}.kind is "{kind}"; it must be one of '
                 f'{", ".join(WAYFIRE_WINDOW_KINDS + OUR_WINDOW_KINDS)} or "none"')
        animate.append(f"{option} = {kind}")
        if kind == "none":
            continue

        curve = animation.get("curve", "linear")
        if curve not in WAYFIRE_CURVES:
            fail(f'animation.{name}.curve is "{curve}"; it must be one of {", ".join(WAYFIRE_CURVES)}')
        duration = f"{animation['duration_ms']}ms {WAYFIRE_CURVES[curve]}"
        if durations.get(kind, duration) != duration:
            fail(f"animation.window_open and animation.window_close both use \"{kind}\" but with "
                 "different timing; Wayfire has one timing per kind of effect")
        durations[kind] = duration

    ours = ["[themed-open-close]"]
    for kind, duration in durations.items():
        (ours if kind in OUR_WINDOW_KINDS else animate).append(f"{kind}_duration = {duration}")
    if len(ours) > 1:
        plugins.append("themed-open-close")
        sections.append(ours)

    sections.append(resize_animation_section(theme_animations))
    return sections, plugins


def shorten_open_and_close(animation_sections, duration_ms):
    """Overrides the open/close duration ([window] quick_open_close_ms),
    keeping the theme's curve."""
    durations = [f"{kind}_duration" for kind in WAYFIRE_WINDOW_KINDS + OUR_WINDOW_KINDS]
    for section in animation_sections:
        for index, line in enumerate(section):
            name, _, value = line.partition(" = ")
            if name in durations:
                curve = value.partition(" ")[2]
                section[index] = f"{name} = {int(duration_ms)}ms {curve}"


def resize_animation_section(animations):
    """The grid plugin's animation section.

    Written even for "none", or the plugin animates with its own defaults.
    """
    animation = animations.get("window_resize", {"kind": "none"})
    kind = animation.get("kind", "none")
    if kind not in WAYFIRE_RESIZE_KINDS:
        fail(f'animation.window_resize.kind is "{kind}"; it must be one of '
             f'{", ".join(WAYFIRE_RESIZE_KINDS)}')
    section = ["[grid]", f"type = {WAYFIRE_RESIZE_KINDS[kind]}"]
    if kind != "none":
        curve = animation.get("curve", "linear")
        if curve not in WAYFIRE_CURVES:
            fail(f'animation.window_resize.curve is "{curve}"; it must be one of '
                 f'{", ".join(WAYFIRE_CURVES)}')
        section.append(f"duration = {animation['duration_ms']}ms {WAYFIRE_CURVES[curve]}")
    return section


# Actions of the shell's run() (shell.qml).
SHELL_ACTIONS = ["app_grid", "volume_up", "volume_down", "volume_mute", "brightness_up", "brightness_down",
                 "media_play_pause", "media_next", "media_previous", "lock", "notification_list", "search",
                 "dashboard", "switch_program", "switch_program_back", "quit_app", "force_quit"]
# Repeated while the key is held.
REPEATING_ACTIONS = ["volume_up", "volume_down", "brightness_up", "brightness_down"]

# [shortcuts] action -> (plugin, option) that takes the key.
COMPOSITOR_ACTIONS = {
    "window_overview": ("scale", "toggle"),
    "close_window": ("core", "close_top_view"),
    "switch_window": ("fast-switcher", "activate"),
    "minimize_window": ("wm-actions", "minimize"),
    "fullscreen_window": ("wm-actions", "toggle_fullscreen"),
    "show_desktop": ("wm-actions", "toggle_showdesktop"),
    "previous_desktop": ("vswitch", "binding_left"),
    "next_desktop": ("vswitch", "binding_right"),
    "window_to_previous_desktop": ("vswitch", "with_win_left"),
    "window_to_next_desktop": ("vswitch", "with_win_right"),
    # Each press goes on from where the window is.
    "snap_left": ("snap-keys", "left"),
    "snap_right": ("snap-keys", "right"),
    "snap_up": ("snap-keys", "up"),
    "snap_down": ("snap-keys", "down"),
    "tile_left": ("grid", "slot_l"),
    "tile_right": ("grid", "slot_r"),
    "tile_top": ("grid", "slot_t"),
    "tile_bottom": ("grid", "slot_b"),
    "tile_top_left": ("grid", "slot_tl"),
    "tile_top_right": ("grid", "slot_tr"),
    "tile_bottom_left": ("grid", "slot_bl"),
    "tile_bottom_right": ("grid", "slot_br"),
    "maximize_window": ("grid", "slot_c"),
    "restore_window": ("grid", "restore"),
}

# Bindings the grid plugin has by default; unbound unless the config sets them.
GRID_OWN_BINDINGS = [
    "slot_l", "slot_r", "slot_t", "slot_b", "slot_tl", "slot_tr", "slot_bl", "slot_br",
    "slot_c", "restore",
]

# [desktops] still / slides_as_two names -> the shell's surface names.
STILL_PARTS = {"dock": "mavernix-dock", "panel": "desktop-panel"}

# vswitch's default bindings; unbound unless the config sets them.
VSWITCH_OWN_BINDINGS = [
    "binding_left", "binding_right", "binding_up", "binding_down",
    "with_win_left", "with_win_right", "with_win_up", "with_win_down",
]

# Compositor actions reachable over the IPC socket (for gestures).
COMPOSITOR_METHODS = {
    "window_overview": "scale/toggle",
    "show_desktop": "wm-actions/toggle_showdesktop",
}

# [gestures] keys: the touchpad-gestures plugin's option names.
GESTURES = [f"{kind}_{fingers}"
            for kind in ("swipe_up", "swipe_down", "swipe_left", "swipe_right", "pinch_in", "pinch_out")
            for fingers in (3, 4)]

# Written by `localectl set-x11-keymap`.
SYSTEM_KEYBOARD_FILE = Path("/etc/X11/xorg.conf.d/00-keyboard.conf")


def system_keyboard(path=SYSTEM_KEYBOARD_FILE):
    """The machine's keyboard settings: { "layout": "de", "variant": ..., ... }.

    Parses `Option "XkbLayout" "de"` lines; empty if there is no file.
    """
    names = {"XkbLayout": "layout", "XkbVariant": "variant",
             "XkbModel": "model", "XkbOptions": "options"}
    found = {}
    try:
        text = path.read_text()
    except OSError:
        return found
    for line in text.splitlines():
        words = shlex.split(line, comments=True)
        if len(words) == 3 and words[0] == "Option" and words[1] in names:
            found[names[words[1]]] = words[2]
    return found


# One folder per connector, named like "card1-eDP-1".
SCREENS_DIRECTORY = Path("/sys/class/drm")

# Screens from this many pixels per inch get scale 2 under "auto". Ordinary
# laptop panels are around 130, high-density ones 190 and up.
DENSE_SCREEN_DPI = 170


def connected_screens(directory=SCREENS_DIRECTORY):
    """The screens that are plugged in:
    { "eDP-1": { "width": 2560, "height": 1600, "dpi": 191.0, "sizes": {"2560x1600"} } }.

    The density comes from the best mode and the EDID's physical width
    (byte 21, centimetres); None if the screen reports no size.
    """
    screens = {}
    for folder in sorted(directory.glob("card*-*")):
        try:
            if (folder / "status").read_text().strip() != "connected":
                continue
            sizes = (folder / "modes").read_text().split()
            width, height = (int("".join(takewhile(str.isdigit, side))) for side in sizes[0].split("x")[:2])
            edid = (folder / "edid").read_bytes()
        except (OSError, ValueError):
            continue
        name = folder.name.split("-", 1)[1]
        width_cm = edid[21] if len(edid) > 22 else 0
        dpi = width / (width_cm / 2.54) if width_cm > 0 else None
        screens[name] = {"width": width, "height": height, "dpi": dpi, "sizes": set(sizes)}
    return screens


# Screens built into the computer, which a closed lid covers.
BUILT_IN_PREFIXES = ("eDP", "LVDS", "DSI")


def lid_is_closed():
    """Whether the laptop's lid is shut, as UPower says; False without a lid
    or without UPower."""
    try:
        answer = subprocess.run(["busctl", "--system", "get-property", "org.freedesktop.UPower",
                                 "/org/freedesktop/UPower", "org.freedesktop.UPower", "LidIsClosed"],
                                capture_output=True, text=True, timeout=2)
    except (OSError, subprocess.TimeoutExpired):
        return False
    return answer.stdout.strip() == "b true"


def turned_off_in_config(config):
    """The screens turned off in the config: [display.screens.NAME] enabled = false."""
    single = config.get("display", {}).get("screens", {})
    return {name for name, own in single.items() if own.get("enabled", True) is False}


def screens_off(config, plugged_in):
    """The screens to turn off: those turned off in the config
    ([display.screens.NAME] enabled = false) and, with [power]
    lid_turns_off_screen, a built-in one while the lid is shut. One plugged
    in screen always stays on, one the user did not turn off if they can."""
    chosen = turned_off_in_config(config)
    off = set(chosen)
    if config.get("power", {}).get("lid_turns_off_screen", False) and lid_is_closed():
        off |= {name for name in plugged_in if name.startswith(BUILT_IN_PREFIXES)}
    if plugged_in and all(name in off for name in plugged_in):
        kept = next((name for name in plugged_in if name not in chosen), plugged_in[0])
        off.discard(kept)
    return off


# CVT reduced blanking (VESA CVT 1.2, as `cvt -r` makes them): a custom mode's
# timings. A laptop's panel keeps its own; the graphics card stretches the
# picture to it.
CVT_RB_MIN_VBLANK_US = 460
CVT_RB_H_BLANK = 160
CVT_RB_H_SYNC = 32
CVT_RB_V_FRONT = 3
CVT_RB_MIN_V_BACK = 6
CVT_CLOCK_STEP_MHZ = 0.25


def cvt_reduced_modeline(width, height, refresh_hz):
    """A modeline as Wayfire's custom_mode reads it: "clock hdisplay ... -vsync"."""
    width -= width % 8
    # The sync's length tells the shape apart.
    v_sync = next((lines for shape, lines in ((4 / 3, 4), (16 / 9, 5), (16 / 10, 6), (5 / 4, 7), (15 / 9, 7))
                   if abs(width / height - shape) < 0.01), 10)
    line_us = (1_000_000 / refresh_hz - CVT_RB_MIN_VBLANK_US) / height
    blank_lines = max(int(CVT_RB_MIN_VBLANK_US / line_us) + 1, CVT_RB_V_FRONT + v_sync + CVT_RB_MIN_V_BACK)
    h_total = width + CVT_RB_H_BLANK
    v_total = height + blank_lines
    clock_mhz = CVT_CLOCK_STEP_MHZ * int(refresh_hz * h_total * v_total / 1_000_000 / CVT_CLOCK_STEP_MHZ)
    h_sync_end = h_total - CVT_RB_H_BLANK // 2
    v_sync_start = height + CVT_RB_V_FRONT
    return (f"{clock_mhz:.2f} {width} {h_sync_end - CVT_RB_H_SYNC} {h_sync_end} {h_total} "
            f"{height} {v_sync_start} {v_sync_start + v_sync} {v_total} +hsync -vsync")


def custom_mode(mode, screen):
    """The modeline for `mode` ("1920x1200@120000") if the screen does not list
    its size, else None: Wayfire sets only listed sizes on a real screen."""
    try:
        size, refresh = str(mode).split("@")
        width, height = map(int, size.split("x"))
        refresh_hz = int(refresh) / 1000
    except ValueError:
        return None
    if "sizes" not in screen or size in screen["sizes"] or refresh_hz <= 0:
        return None
    return cvt_reduced_modeline(width, height, refresh_hz)


def ask_compositor(method):
    """The running compositor's answer to `method` (compositor_call.py);
    None outside a session, or if it does not answer."""
    path = os.environ.get("WAYFIRE_SOCKET")
    if not path:
        return None
    body = json.dumps({"method": method, "data": {}}).encode()
    try:
        with socket.socket(socket.AF_UNIX) as connection:
            connection.settimeout(2)
            connection.connect(path)
            connection.sendall(struct.pack("<I", len(body)) + body)
            (length,) = struct.unpack("<I", connection.recv(4, socket.MSG_WAITALL))
            return json.loads(connection.recv(length, socket.MSG_WAITALL))
    except (OSError, ValueError, struct.error):
        return None


def screen_modes():
    """Each screen's mode now, as the compositor reports it (its screen-modes
    plugin): { "HEADLESS-1": { "width": 1280, "height": 800 } }. For screens
    the kernel does not list, a virtual one say."""
    answer = ask_compositor("screen-modes/list")
    if not isinstance(answer, dict):
        return {}
    modes = {}
    for screen in answer.get("screens", []):
        current = screen.get("current", {})
        if screen.get("name") and current.get("width") and current.get("height"):
            modes[screen["name"]] = {"width": current["width"], "height": current["height"]}
    return modes


def screen_positions():
    """Where the running compositor has put each screen, and how wide it is
    there: { "HDMI-A-1": { "position": "1920,0", "width": 1280 } }.

    Empty outside a session, or if the compositor does not answer.
    """
    outputs = ask_compositor("window-rules/list-outputs")
    if not isinstance(outputs, list):
        return {}
    return {output["name"]: {"position": f'{int(output["geometry"]["x"])},{int(output["geometry"]["y"])}',
                             "width": int(output["geometry"]["width"])}
            for output in outputs if "name" in output and "geometry" in output}


ROTATED = ("90", "270", "flipped-90", "flipped-270")


def drawn_size(own, scale, screen):
    """How large a screen is on the desktop with these settings, as
    (width, height); None if unknown."""
    try:
        width, height = (int(side) for side in str(own["mode"]).split("@")[0].split("x"))
    except (KeyError, ValueError):
        width, height = screen.get("width"), screen.get("height")
    if not width or not height:
        return None
    if str(own.get("transform", "normal")) in ROTATED:
        width, height = height, width
    return round(width / float(scale)), round(height / float(scale))


# Two screens touch when they share this much of an edge (or all of the
# shorter one's); less, and the pointer could hardly cross. As the settings'
# src/apps/settings/screen-layout.hpp.
LEAST_SHARED_EDGE_PX = 100


def covers(one, other):
    """Whether two (x, y, width, height) screens overlap."""
    return (one[0] < other[0] + other[2] and other[0] < one[0] + one[2]
            and one[1] < other[1] + other[3] and other[1] < one[1] + one[3])


def touching(one, other):
    """Whether two (x, y, width, height) screens share enough of an edge."""
    if one[0] + one[2] == other[0] or other[0] + other[2] == one[0]:
        shared = min(one[1] + one[3], other[1] + other[3]) - max(one[1], other[1])
        return shared >= min(LEAST_SHARED_EDGE_PX, one[3], other[3])
    if one[1] + one[3] == other[1] or other[1] + other[3] == one[1]:
        shared = min(one[0] + one[2], other[0] + other[2]) - max(one[0], other[0])
        return shared >= min(LEAST_SHARED_EDGE_PX, one[2], other[2])
    return False


def beside(moved, others):
    """The place nearest to `moved` where it touches one of `others` and covers none."""
    x, y, width, height = moved

    def along(wanted, size, start, length):
        share = min(LEAST_SHARED_EDGE_PX, size, length)
        return max(start - size + share, min(wanted, start + length - share))

    places = []
    for other_x, other_y, other_width, other_height in others:
        at_y = along(y, height, other_y, other_height)
        at_x = along(x, width, other_x, other_width)
        places += [(other_x + other_width, at_y), (other_x - width, at_y),
                   (at_x, other_y + other_height), (at_x, other_y - height)]
    free = [place for place in places if not any(covers((*place, width, height), other) for other in others)]
    return min(free, key=lambda place: (place[0] - x) ** 2 + (place[1] - y) ** 2, default=(x, y))


def tidied(placed, main):
    """Screens as { NAME: (x, y, width, height) } with every one touching the
    rest: the main one stays, and the others in turn, nearest first, keep
    their place if it touches one already placed and covers none, or are
    moved beside them. After a change of size the saved places no longer fit."""
    middle = (placed[main][0] + placed[main][2] / 2, placed[main][1] + placed[main][3] / 2)

    def distance(name):
        x, y, width, height = placed[name]
        return abs(x + width / 2 - middle[0]) + abs(y + height / 2 - middle[1])

    done = {main: placed[main]}
    for name in sorted((name for name in placed if name != main), key=distance):
        screen = placed[name]
        others = list(done.values())
        if any(covers(screen, other) for other in others) or not any(touching(screen, other) for other in others):
            screen = (*beside(screen, others), screen[2], screen[3])
        done[name] = screen
    return done


def screen_scale(own, general, screen):
    """The scale a screen is drawn at: its own, the general one, or for
    "auto" 2 on a dense screen and 1 on any other."""
    scale = own.get("scale", general)
    if scale != "auto":
        return scale
    dpi = screen.get("dpi")
    # A smaller mode stretched to the panel is that much less dense.
    native_width = screen.get("width")
    try:
        chosen_width = int(str(own["mode"]).split("x")[0])
    except (KeyError, ValueError):
        chosen_width = None
    if dpi is not None and native_width and chosen_width:
        dpi = dpi * chosen_width / native_width
    return 2 if dpi is not None and dpi >= DENSE_SCREEN_DPI else 1


def display_sections(config):
    """Output sections from the config's [display] table.

    `scale` is a number or "auto"; [display.screens.NAME] overrides one
    screen. A screen plugged in later gets the compositor's default, 1.
    With several screens, one the config does not place keeps where it is
    now: rewriting the config would otherwise undo an arrangement made
    while the session runs. Once a screen is to be wider or narrower than
    it is now, those places no longer fit and Wayfire places them anew; and
    screens the config places are moved to touch again (tidied). A screen to
    be turned off (screens_off) gets only `mode = off`.
    """
    wishes = config.get("display", {})
    general = wishes.get("scale", "auto")
    single = wishes.get("screens", {})
    sections = []
    screens = connected_screens()
    shown = screen_modes()
    for name, mode in shown.items():
        screens.setdefault(name, mode)
    names = sorted(set(screens) | set(single))
    scales = {name: screen_scale(single.get(name, {}), general, screens.get(name, {})) for name in names}
    current = screen_positions()
    sizes = {name: drawn_size(single.get(name, {}), scales[name], screens.get(name, {})) for name in names}
    for name, now in current.items():
        size = sizes.get(name)
        # Fractional scales round to the pixel.
        if size is not None and abs(size[0] - now["width"]) > 1:
            current = {}
            break
    if len(current) < 2:
        current = {}

    # Where each screen goes: the config's place, else where it is now.
    places = {}
    for name in names:
        written = single.get(name, {}).get("position", current.get(name, {}).get("position"))
        try:
            places[name] = tuple(int(number) for number in str(written).split(","))
        except ValueError:
            continue
    # Plugged in: those the compositor shows, if it answers, else those the
    # kernel reports; and those it does not show because they were turned
    # off here (by the config, or a built-in one by the closed lid, if the
    # user wants that). A connector the compositor does not show otherwise (a
    # nested session's host screens) is not one of ours.
    turned_off_here = turned_off_in_config(config)
    if config.get("power", {}).get("lid_turns_off_screen", False):
        turned_off_here |= {name for name in screens if name.startswith(BUILT_IN_PREFIXES)}
    plugged = [name for name in names
               if name in (shown or screens) or (name in screens and name in turned_off_here)]
    off = screens_off(config, plugged)
    plugged_in = [name for name in plugged if name not in off]
    if len(plugged_in) > 1 and all(name in places and len(places[name]) == 2 and sizes[name] for name in plugged_in):
        main = wishes.get("main_screen")
        main = main if main in plugged_in else plugged_in[0]
        placed = tidied({name: (*places[name], *sizes[name]) for name in plugged_in}, main)
        places.update({name: screen[:2] for name, screen in placed.items()})

    for name in names:
        if name in off:
            sections.append([f"[output:{name}]", "mode = off"])
            continue
        own = single.get(name, {})
        scale = scales[name]
        lines = [f"[output:{name}]", f"scale = {scale}"]
        for key in ("mode", "transform"):
            if key in own:
                lines.append(f"{key} = {own[key]}")
        if screen_vrr(name, own) == "always":
            lines.append("vrr = true")
        if name in places and len(places[name]) == 2:
            lines.append(f"position = {places[name][0]},{places[name][1]}")
        elif "position" in own:
            lines.append(f"position = {own['position']}")
        modeline = custom_mode(own["mode"], screens.get(name, {})) if "mode" in own else None
        if modeline is not None:
            lines.append(f"custom_mode = {modeline}")
        sections.append(lines)
    return sections


# [display.screens.NAME] vrr: never, while a full-screen window shows (the
# game-vrr plugin), or always (Wayfire's own).
VRR_CHOICES = ("off", "games", "always")


def screen_vrr(name, own):
    """One screen's variable refresh rate choice, "off" if it has none."""
    vrr = own.get("vrr", "off")
    if vrr not in VRR_CHOICES:
        fail(f'[display.screens.{name}] vrr is "{vrr}"; it must be one of {", ".join(VRR_CHOICES)}')
    return vrr


def game_vrr_section(config):
    """The screens with variable refresh rate only for full-screen windows.
    Returns (section or None, plugins)."""
    single = config.get("display", {}).get("screens", {})
    names = sorted(name for name, own in single.items() if screen_vrr(name, own) == "games")
    if not names:
        return None, []
    return ["[game-vrr]", f"screens = {' '.join(names)}"], ["game-vrr"]


def x11_windows_section(config):
    """[window] borderless_full_screen: X11 games get the screen they ask
    for. A full-screen one goes there rather than to the focused screen; a
    frameless one that asks to cover a screen (a game's "borderless full
    screen") is made full screen, not fitted between the menu bar and the
    dock. [window] x11_moves_need_button: an X11 window may ask to be moved
    or resized only while a button or finger is down (Steam asks at other
    times, and would stick to the pointer)."""
    window = config.get("window", {})
    values = {}
    for key, default in (("borderless_full_screen", True), ("x11_moves_need_button", True)):
        values[key] = window.get(key, default)
        if not isinstance(values[key], bool):
            fail(f"[window] {key} must be true or false")
    return ["[x11-windows]", f"games = {yes_or_no(values['borderless_full_screen'])}",
            f"moves_need_button = {yes_or_no(values['x11_moves_need_button'])}"]


def shake_to_find_plugins(config):
    """[input] shake_to_find: shaking the pointer makes it big for a moment,
    as on El Capitan. Off unless asked for; the plugin loads only then."""
    wanted = config.get("input", {}).get("shake_to_find", False)
    if not isinstance(wanted, bool):
        fail("[input] shake_to_find must be true or false")
    return ["shake-to-find"] if wanted else []


def shake_to_find_section(config):
    """[input] shake_sensitivity: how hard a shake must be, 1 (a little) to
    5 (a lot); 3 when left out."""
    level = config.get("input", {}).get("shake_sensitivity", 3)
    if isinstance(level, bool) or not isinstance(level, int) or not 1 <= level <= 5:
        fail("[input] shake_sensitivity must be a whole number from 1 to 5")
    return ["[shake-to-find]", f"sensitivity = {level}"]


def display_flag(config, key, default):
    value = config.get("display", {}).get(key, default)
    if not isinstance(value, bool):
        fail(f"[display] {key} must be true or false")
    return value


def x11_settings_section(config):
    """The x11-settings plugin makes the main screen Xwayland's primary one,
    unless [display] x11_primary is false, and with [display] sharp_x11 sets
    Xft.dpi from its scale. It is told when Xwayland is ready (the [core]
    line xwayland_ready_line())."""
    return ["[x11-settings]", f"primary_screen = {yes_or_no(display_flag(config, 'x11_primary', True))}",
            f"dpi = {yes_or_no(display_flag(config, 'sharp_x11', False))}"]


def xwayland_ready_line():
    return f"xwayland_startup_script = python3 {SESSION_DIR / 'compositor_call.py'} x11-settings/xwayland-ready"


def workarounds_section(config):
    """[input] middle_click_paste: false takes the primary selection away,
    which Wayfire reads only when it starts. [display] sharp_x11: X11
    programs are drawn at the screen's own pixels instead of stretched,
    sizing themselves by Xft.dpi (x11_settings_section)."""
    paste = config.get("input", {}).get("middle_click_paste", True)
    if not isinstance(paste, bool):
        fail("[input] middle_click_paste must be true or false")
    return ["[workarounds]", f"disable_primary_selection = {yes_or_no(not paste)}",
            f"force_xwayland_scaling = {yes_or_no(display_flag(config, 'sharp_x11', False))}"]


def yes_or_no(value):
    return "true" if value else "false"


# The pointers' size when the theme names none, as Wayfire's own default.
DEFAULT_CURSOR_SIZE = 24

# [input] keyboard_switch_key -> XKB option.
LAYOUT_SWITCH_OPTIONS = {
    "ctrl_space": "grp:ctrl_space_toggle",
    "alt_shift": "grp:alt_shift_toggle",
    "caps_lock": "grp:caps_toggle",
}


def keyboard_lines(config):
    """The compositor's `xkb_*` lines, from the config's [input] table.

    The config's layout wins over the machine's. A config that names layouts
    names their variants too, so the machine's variant is not carried over.
    """
    wishes = config.get("input", {})
    machine = system_keyboard()
    if "keyboard_layout" in wishes:
        machine.pop("layout", None)
        machine.pop("variant", None)

    values = {}
    for name in ("layout", "variant", "model", "options"):
        value = wishes.get(f"keyboard_{name}", machine.get(name))
        if value:
            values[name] = value

    switch_key = wishes.get("keyboard_switch_key", "")
    if switch_key:
        if switch_key not in LAYOUT_SWITCH_OPTIONS:
            fail(f'[input] keyboard_switch_key is "{switch_key}"; '
                 f"it must be one of {', '.join(LAYOUT_SWITCH_OPTIONS)}, or empty for none")
        # With one layout the option would only steal the key from programs.
        if "," in values.get("layout", ""):
            options = [values["options"]] if "options" in values else []
            options.append(LAYOUT_SWITCH_OPTIONS[switch_key])
            values["options"] = ",".join(options)

    return [f"xkb_{name} = {value}" for name, value in values.items()]


def input_section(config, theme):
    """Keyboard and touchpad settings, from the config's [input] table, and
    the theme's mouse pointers ([cursors]; else the system's)."""
    wishes = config.get("input", {})
    lines = ["[input]"]
    lines += keyboard_lines(config)
    cursors = theme.get("cursors", {})
    lines.append(f"cursor_theme = {cursors.get('theme', 'default')}")
    lines.append(f"cursor_size = {cursors.get('size', DEFAULT_CURSOR_SIZE)}")
    if "key_repeat_delay_ms" in wishes:
        lines.append(f"kb_repeat_delay = {wishes['key_repeat_delay_ms']}")
    if "key_repeat_per_second" in wishes:
        lines.append(f"kb_repeat_rate = {wishes['key_repeat_per_second']}")
    if "tap_to_click" in wishes:
        lines.append(f"tap_to_click = {yes_or_no(wishes['tap_to_click'])}")
    if "secondary_click" in wishes:
        methods = {"two_fingers": "clickfinger", "corner": "button-areas"}
        if wishes["secondary_click"] not in methods:
            fail(f'[input] secondary_click is "{wishes["secondary_click"]}"; '
                 f"it must be one of {', '.join(methods)}")
        lines.append(f"click_method = {methods[wishes['secondary_click']]}")
    if "natural_scroll" in wishes:
        lines.append(f"natural_scroll = {yes_or_no(wishes['natural_scroll'])}")
    if "mouse_natural_scroll" in wishes:
        lines.append(f"mouse_natural_scroll = {yes_or_no(wishes['mouse_natural_scroll'])}")
    if "mouse_scroll_speed" in wishes:
        scroll = wishes["mouse_scroll_speed"]
        if isinstance(scroll, bool) or not isinstance(scroll, (int, float)) or scroll <= 0:
            fail(f"[input] mouse_scroll_speed is {scroll!r}; it must be a number above 0 (1 is unchanged)")
        lines.append(f"mouse_scroll_speed = {scroll}")
    if "left_handed" in wishes:
        lines.append(f"left_handed_mode = {yes_or_no(wishes['left_handed'])}")
    for device in ("mouse", "touchpad"):
        if f"{device}_speed" in wishes:
            speed = wishes[f"{device}_speed"]
            if isinstance(speed, bool) or not isinstance(speed, (int, float)) or not -1 <= speed <= 1:
                fail(f"[input] {device}_speed is {speed!r}; it must be a number from -1 to 1")
            lines.append(f"{device}_cursor_speed = {speed}")
        if f"{device}_acceleration" in wishes:
            profile = "adaptive" if wishes[f"{device}_acceleration"] else "flat"
            lines.append(f"{device}_accel_profile = {profile}")
    return lines


def idle_section(config):
    """Screen blanking from [idle]; locking is the shell's."""
    seconds = config.get("idle", {}).get("screen_off_after_seconds", 0)
    return [
        "[idle]",
        # -1 is "never".
        f"dpms_timeout = {seconds if seconds > 0 else -1}",
        "screensaver_timeout = -1",
    ]


def command_lines(config):
    """Keys that run a program, from the config's [commands] table.

    Compositor bindings, so they work even while the shell is down.
    """
    lines = []
    for name, entry in config.get("commands", {}).items():
        # null is how a user override deletes a command.
        if entry is None or not entry.get("key"):
            continue
        if "run" not in entry:
            fail(f'[commands] {name} needs a `key` and a `run` list')
        binding = "repeatable_binding" if entry.get("repeat", False) else "binding"
        lines += [
            f"{binding}_run_{name} = {entry['key']}",
            f"command_run_{name} = {shlex.join(entry['run'])}",
        ]
    return lines


def compositor_key_sections(config):
    """Keys for COMPOSITOR_ACTIONS other than the window overview.

    An empty key becomes "none"; left out, a plugin keeps its default key.
    """
    shortcuts = config.get("shortcuts", {})
    by_section = {}
    for action, (section, option) in COMPOSITOR_ACTIONS.items():
        if action == "window_overview" or action not in shortcuts:
            continue
        key = shortcuts[action] or "none"
        by_section.setdefault(section, []).append(f"{option} = {key}")
    return by_section


def game_keys_section(config):
    """The function keys among the shortcuts, alone and without a modifier,
    which the game-keys plugin hands to games instead: full-screen windows,
    and those [game_keys] games names (or every X11 program, with all_x11).

    Not the full screen key: a window put full screen by the compositor
    may not know it, and could not be brought back.
    """
    entries = [(action, key) for action, key in config.get("shortcuts", {}).items()
               if action != "fullscreen_window"]
    entries += [(name, entry.get("key")) for name, entry in config.get("commands", {}).items()
                if entry is not None]
    keys = []
    for _, text in entries:
        for alternative in (text or "").split("|"):
            key = alternative.strip()
            if re.fullmatch(r"KEY_F([1-9]|1[0-2])", key) and key not in keys:
                keys.append(key)
    # [game_keys]: which windows besides full-screen ones get the keys.
    wishes = config.get("game_keys", {})
    games = wishes.get("games", ["steam_app_*", "Minecraft*"])
    all_x11 = wishes.get("all_x11", False)
    if not isinstance(games, list) or not all(isinstance(game, str) and game.strip() and " " not in game
                                              for game in games):
        fail("[game_keys] games must be a list of app IDs or patterns without spaces, such as \"steam_app_*\"")
    if not isinstance(all_x11, bool):
        fail("[game_keys] all_x11 must be true or false")
    return ["[game-keys]", f"keys = {' '.join(keys)}", f"programs = {' '.join(games)}",
            f"all_x11 = {yes_or_no(all_x11)}"]


def shell_actions(theme):
    """Shell actions under this theme, including the window overview when
    the theme has the shell draw it."""
    drawn_by = theme.get("window_overview", {}).get("drawn_by", "compositor")
    if drawn_by not in ("compositor", "shell"):
        fail(f'window_overview.drawn_by is "{drawn_by}"; it must be "compositor" or "shell"')
    return SHELL_ACTIONS + (["window_overview"] if drawn_by == "shell" else [])


def with_quit_closing_app(config):
    """[window] quit_closes_app: the close_window key quits the whole
    program (the shell's quit_app), as on OS X, unless quit_app has a key of
    its own."""
    quits = config.get("window", {}).get("quit_closes_app", False)
    if not isinstance(quits, bool):
        fail("[window] quit_closes_app must be true or false")
    shortcuts = dict(config.get("shortcuts", {}))
    if quits and shortcuts.get("close_window") and not shortcuts.get("quit_app"):
        shortcuts["quit_app"] = shortcuts["close_window"]
        # Empty, not left out: left out, Wayfire would take its own keys for it.
        shortcuts["close_window"] = ""
    return {**config, "shortcuts": shortcuts}


def with_snap_keys(config):
    """[window] snap_keys: with `false`, no key puts a window on a part of the screen."""
    wanted = config.get("window", {}).get("snap_keys", True)
    if not isinstance(wanted, bool):
        fail("[window] snap_keys must be true or false")
    if wanted:
        return config
    # Empty, not left out: left out, a plugin would take its own key.
    shortcuts = {action: "" if action.startswith(("snap_", "tile_")) else key
                 for action, key in config.get("shortcuts", {}).items()}
    return {**config, "shortcuts": shortcuts}


def shell_command(action):
    """The command that asks the running shell to do something."""
    return f"qs -p {SHELL_DIR} ipc call shell run {action}"


def gesture_section(config, theme):
    """The [gestures] table; returns (section, plugins).

    Without the table the plugin is not loaded.
    """
    gestures = config.get("gestures", {})
    if not gestures:
        return [], []

    lines = ["[touchpad-gestures]"]
    for gesture, wish in gestures.items():
        if gesture in ("swipe_distance", "pinch_change"):
            lines.append(f"{gesture} = {wish}")
            continue
        if gesture not in GESTURES:
            fail(f'[gestures] names "{gesture}", which is no gesture; known: {", ".join(GESTURES)}')

        if isinstance(wish, dict):
            if "run" not in wish:
                fail(f"[gestures] {gesture} is a table and so needs a `run` list")
            command = shlex.join(wish["run"])
        elif wish in shell_actions(theme):
            command = shell_command(wish)
        elif wish in COMPOSITOR_METHODS:
            command = f"python3 {SESSION_DIR / 'compositor_call.py'} {COMPOSITOR_METHODS[wish]}"
        else:
            known = shell_actions(theme) + list(COMPOSITOR_METHODS)
            fail(f'[gestures] {gesture} asks for "{wish}", which a gesture cannot do; '
                 f"known: {', '.join(known)}, or a table with `run`")
        lines.append(f"{gesture} = {command}")
    return lines, ["touchpad-gestures"]


def shortcut_section(config, theme):
    """The command plugin's bindings: shell [shortcuts] and [commands]."""
    shortcuts = config.get("shortcuts", {})
    lines = command_lines(config)
    for action, key in shortcuts.items():
        if action in shell_actions(theme):
            pass
        elif action in COMPOSITOR_ACTIONS:
            continue
        else:
            known = SHELL_ACTIONS + list(COMPOSITOR_ACTIONS)
            fail(f'[shortcuts] names "{action}", which the desktop cannot do; '
                 f"known: {', '.join(known)}")
        if not key:
            continue
        binding = "repeatable_binding" if action in REPEATING_ACTIONS else "binding"
        lines += [
            f"{binding}_{action} = {key}",
            f"command_{action} = {shell_command(action)}",
        ]
    return ["[command]"] + lines if lines else []


def window_handling_sections(config, theme, grid_section, grid_key_lines):
    """Moving, resizing and snapping windows, from the config's [window].

    Returns the move, resize and shared-edges sections; adds keys and an
    optional quicker animation to `grid_section`.
    """
    window = config.get("window", {})
    preview = theme.get("window", {}).get("snap_preview", {})

    given = {line.split(" = ")[0] for line in grid_key_lines}
    grid_section += grid_key_lines
    grid_section += [f"{binding} = none" for binding in GRID_OWN_BINDINGS if binding not in given]
    quick_ms = window.get("quick_resize_ms")
    if quick_ms is not None:
        grid_section[:] = [line for line in grid_section if not line.startswith("duration = ")]
        grid_section.append(f"duration = {int(quick_ms)}ms circle")

    # Held while dragging anywhere on a window: left moves, right resizes.
    drag_key = window.get("drag_key", "")
    move_with = f"{drag_key} BTN_LEFT" if drag_key else "none"
    resize_with = f"{drag_key} BTN_RIGHT" if drag_key else "none"

    snaps = window.get("snap_to_edges", False)
    # -1 is Wayfire's "never".
    to_next_desktop_ms = int(config.get("desktops", {}).get("drag_to_edge_ms", -1))
    move = [
        "[move]",
        f"activate = {move_with}",
        f"enable_snap = {yes_or_no(snaps)}",
        f"enable_snap_off = {yes_or_no(snaps)}",
        f"snap_threshold = {int(window.get('snap_distance', 10))}",
        f"quarter_snap_threshold = {int(window.get('snap_corner_distance', 50))}",
        f"workspace_switch_after = {to_next_desktop_ms}",
        f"preview_base_color = {wayfire_color(preview.get('color', '#80808040'))}",
        f"preview_base_border = {wayfire_color(preview.get('border_color', '#808080c0'))}",
        f"preview_border_width = {int(preview.get('border_width', 2))}",
    ]
    shared_edges = ["[shared-edges]", f"enabled = {yes_or_no(window.get('shared_edges', True))}"]
    return [move, ["[resize]", f"activate = {resize_with}"], shared_edges]


def wayfire_curve(curve, where):
    """A theme's curve as Wayfire writes one.

    A curve is a name from WAYFIRE_CURVES or four CSS cubic-bezier numbers;
    `where` names the theme entry for error messages.
    """
    if isinstance(curve, list):
        if len(curve) != 4 or not all(isinstance(number, (int, float)) for number in curve):
            fail(f"{where} is a list and so must be four numbers, [x1, y1, x2, y2]")
        return "cubic-bezier " + " ".join(str(number) for number in curve)
    if curve not in WAYFIRE_CURVES:
        fail(f'{where} is "{curve}"; it must be one of {", ".join(WAYFIRE_CURVES)} or four numbers')
    return WAYFIRE_CURVES[curve]


def most_desktops(config):
    """How many desktops there can be at most ([desktops] most)."""
    return int(config.get("desktops", {}).get("most", 16))


def desktop_count(config):
    """How many desktops the session starts with ([desktops] count)."""
    count = int(config.get("desktops", {}).get("count", 1))
    if not 1 <= count <= most_desktops(config):
        fail(f"[desktops] count is {count}; it must be between 1 and {most_desktops(config)}")
    return count


def dashboard_enabled(config):
    """Whether the Dashboard widget space feature is switched on."""
    return config.get("features", {}).get("dashboard") == "on"


def desktop_sections(config, theme, key_lines):
    """Desktops as one row of Wayfire workspaces, switched by vswitch
    (keys) and vswipe (touchpad). Returns (lines for [core], sections, plugins).
    """
    wishes = config.get("desktops", {})
    looks = theme.get("desktops", {})
    motion = theme.get("animation", {}).get("desktop_switch", {})

    total = desktop_count(config) + (1 if dashboard_enabled(config) else 0)
    core = [f"vwidth = {total}", "vheight = 1"]

    gap = looks.get("gap", 0)
    gap_color = wayfire_color(looks.get("gap_color", "#000000"))
    duration = "0ms linear"
    if motion:
        curve = wayfire_curve(motion.get("curve", "linear"), "animation.desktop_switch.curve")
        duration = f"{motion['duration_ms']}ms {curve}"

    given = {line.split(" = ")[0] for line in key_lines}
    vswitch = ["[vswitch]"] + key_lines
    vswitch += [f"{binding} = none" for binding in VSWITCH_OWN_BINDINGS if binding not in given]
    vswitch += [
        f"gap = {gap}",
        f"background = {gap_color}",
        f"duration = {duration}",
        "wraparound = false",
    ]
    own_desktop = wishes.get("full_screen_apart", False)
    if not isinstance(own_desktop, bool):
        fail("[desktops] full_screen_apart must be true or false")
    # Loaded either way: see the plugin on why it is switched, not left out.
    sections = [vswitch, ["[fullscreen-desktops]", f"enabled = {str(own_desktop).lower()}"]]
    plugins = ["fullscreen-desktops"]

    # still-surfaces keeps shell parts still while desktops slide, or slides
    # them "as two": the old desktop keeps a snapshot, the new one the live part.
    still = wishes.get("still", [])
    as_two = wishes.get("slides_as_two", [])
    for key, parts in (("still", still), ("slides_as_two", as_two)):
        for part in parts:
            if part not in STILL_PARTS:
                fail(f'[desktops] {key} names "{part}"; known: {", ".join(STILL_PARTS)}')
    surface_names = dict(STILL_PARTS)
    if config.get("dock", {}).get("window_reflections"):
        surface_names["dock"] += " mavernix-dock-shelf"
    if still or as_two:
        sections.append([
            "[still-surfaces]",
            "during = vswitch vswipe move" if "dock" in still else "during = vswitch vswipe",
            "names = " + " ".join(surface_names[part] for part in still),
            "sliding = " + " ".join(surface_names[part] for part in as_two),
        ])
        plugins.append("still-surfaces")

    fingers = int(wishes.get("swipe_fingers", 0))
    if fingers:
        sections.append([
            "[vswipe]",
            f"fingers = {fingers}",
            "enable_horizontal = true",
            # Vertical swipes belong to [gestures].
            "enable_vertical = false",
            "enable_free_movement = false",
            "enable_smooth_transition = true",
            "speed_factor = 420.0",
            "duration = 170ms",
            f"gap = {gap}",
            f"background = {gap_color}",
        ])
        plugins.append("vswipe")
    return core, sections, plugins


def uncovered_color_lines(theme):
    """[core] background_color, the colour where nothing is drawn: only seen
    where Notification Center pushes the desktop aside (desktop-aside). There
    it is the list's own colour, so that a frame the shell draws late shows
    as the list rather than as a dark gap; under a translucent menu bar too.
    Left out for other themes."""
    if theme.get("animation", {}).get("notification_list", {}).get("kind") != "push":
        return []
    fill = theme.get("notifications", {}).get("list", {}).get("background", {})
    stops = [fill["color"]] if "color" in fill else fill.get("gradient", [])
    if not stops:
        return []
    return [f"background_color = {wayfire_color(stops[len(stops) // 2])}"]


def wayfire_color(text):
    """ "#rrggbb" or "#rrggbbaa" as Wayfire's four 0..1 numbers."""
    digits = text.lstrip("#")
    if len(digits) == 6:
        digits += "ff"
    return " ".join(f"{int(digits[index:index + 2], 16) / 255:.3f}" for index in (0, 2, 4, 6))


def window_overview_section(config, theme):
    """The scale plugin (window overview): its key from the config, its
    looks from the theme's [window_overview]."""
    lines = ["[scale]"]
    key = config.get("shortcuts", {}).get("window_overview") or None
    if "window_overview" in shell_actions(theme):
        key = None
    # Explicit "none", or the plugin keeps its own default key.
    lines.append(f"toggle = {key if key is not None else 'none'}")

    looks = theme.get("window_overview", {})
    if "spacing" in looks:
        lines.append(f"spacing = {looks['spacing']}")
    if "outer_margin" in looks:
        lines.append(f"outer_margin = {looks['outer_margin']}")
    if "other_windows_opacity" in looks:
        lines.append(f"inactive_alpha = {looks['other_windows_opacity']}")
    if "titles" in looks:
        names = {"all": "all", "pointer": "mouse", "none": "never"}
        if looks["titles"] not in names:
            fail(f'window_overview.titles is "{looks["titles"]}"; it must be one of {", ".join(names)}')
        lines.append(f"title_overlay = {names[looks['titles']]}")
    if "title_font_size" in looks:
        lines.append(f"title_font_size = {looks['title_font_size']}")
    if "title_position" in looks:
        lines.append(f"title_position = {looks['title_position']}")
    if "title_color" in looks:
        lines.append(f"text_color = {wayfire_color(looks['title_color'])}")
    if "title_background" in looks:
        lines.append(f"bg_color = {wayfire_color(looks['title_background'])}")
    duration = theme.get("animation", {}).get("window_overview", {}).get("duration_ms")
    if duration is not None:
        lines.append(f"duration = {duration}ms")
    return lines


def take_out_plugins(text):
    """Takes `plugins` lines out of [core] in the user's own Wayfire settings.

    Returns (the rest of the text, the plugin names). Left in, the line would
    replace the session's whole list, and the desktop would not start; the
    names are added to the list instead.
    """
    kept = []
    names = []
    section = None
    for line in text.splitlines(keepends=True):
        header = re.fullmatch(r"\s*\[([^\]]*)\]\s*", line)
        if header:
            section = header.group(1).strip()
        elif section == "core":
            key, separator, value = line.partition("=")
            if separator and key.strip() == "plugins":
                names += value.split()
                continue
        kept.append(line)
    return "".join(kept), names


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("config", type=Path, help="desktop config, e.g. data/config/plain.toml")
    parser.add_argument("output", type=Path, help="Wayfire config file to write")
    parser.add_argument("--extra", type=Path, help="file with further sections to append")
    parser.add_argument("--extra-plugins", default="", help="further plugin names, space-separated")
    parser.add_argument(
        "--autostart", action="append", default=[], metavar="NAME=COMMAND",
        help="a program to start with the session; may be given several times",
    )
    arguments = parser.parse_args()

    config = with_user_choices(load_desktop_config(arguments.config), arguments.config)
    config = with_quit_closing_app(with_snap_keys(without_switched_off(config, load_features())))
    if "theme" not in config:
        fail(f"{arguments.config} does not name a theme")
    theme_dir = find_theme(config["theme"], borrowed_parts(config))
    theme = load_toml(theme_dir / "theme.toml")

    plugins = list(BASE_PLUGINS)
    sections = [decoration_section(config, theme_dir)]
    blur, blur_plugins = blur_section(config, theme)
    if blur:
        sections.append(blur)
    plugins += blur_plugins

    animations, animation_plugins = animation_sections(
        theme,
        enabled=config.get("window", {}).get("animations", True),
        minimize_effect=config.get("window", {}).get("minimize_effect"))
    quick_open_close_ms = config.get("window", {}).get("quick_open_close_ms")
    if quick_open_close_ms is not None:
        shorten_open_and_close(animations, quick_open_close_ms)
    sections += animations
    plugins += animation_plugins

    shortcuts = shortcut_section(config, theme)
    if shortcuts:
        sections.append(shortcuts)
    sections.append(window_overview_section(config, theme))
    sections.append(game_keys_section(config))
    sections.append(input_section(config, theme))
    plugins += shake_to_find_plugins(config)
    sections.append(shake_to_find_section(config))
    sections.append(idle_section(config))
    sections += display_sections(config)
    vrr, vrr_plugins = game_vrr_section(config)
    if vrr:
        sections.append(vrr)
    plugins += vrr_plugins
    sections.append(x11_settings_section(config))
    sections.append(x11_windows_section(config))
    sections.append(workarounds_section(config))
    gestures, gesture_plugins = gesture_section(config, theme)
    if gestures:
        sections.append(gestures)
    plugins += gesture_plugins
    compositor_keys = compositor_key_sections(config)
    desktop_core, desktop_parts, desktop_plugins = desktop_sections(
        config, theme, compositor_keys.pop("vswitch", []))
    compositor_keys.setdefault("core", []).extend(desktop_core + uncovered_color_lines(theme) + [xwayland_ready_line()])
    sections += desktop_parts
    plugins += desktop_plugins
    grid_section = next(section for section in sections if section[0] == "[grid]")
    sections += window_handling_sections(config, theme, grid_section, compositor_keys.pop("grid", []))
    for section, lines in compositor_keys.items():
        if section != "core":
            sections.append([f"[{section}]"] + lines)

    if config.get("dock", {}).get("window_reflections"):
        spread = config["dock"].get("window_reflection_blur", 9.0)
        if isinstance(spread, bool) or not isinstance(spread, (int, float)) or not 0 <= spread <= 12:
            fail("dock.window_reflection_blur must be between 0 and 12")
        plugins.append("dock-window-reflections")
        sections.append(["[dock-window-reflections]", f"blur = {spread}"])
    # [session] note_closed_programs: a line in the journal when a program
    # with a window loses its connection (the closed-programs plugin).
    if config.get("session", {}).get("note_closed_programs", True):
        plugins.append("closed-programs")
    plugins += arguments.extra_plugins.split()

    own = settings_home() / "wayfire.ini"
    own_text = None
    try:
        own_text = own.read_text()
    except FileNotFoundError:
        pass
    except (OSError, UnicodeDecodeError) as error:
        print(f"make_wayfire_config: left out {own}: {error}", file=sys.stderr)
    if own_text is not None:
        own_text, own_plugins = take_out_plugins(own_text)
        plugins += [name for name in own_plugins if name not in plugins]

    lines = [
        f"# Written by make_wayfire_config.py from {arguments.config.name}",
        f"# and the theme in {theme_dir}. Do not edit; change those instead.",
        "",
        "[core]",
        f"plugins = {' '.join(plugins)}",
        # Tell clients that leave decoration mode unset (e.g. Qt 6.10) to use
        # themed-decoration instead of drawing a fallback client-side bar.
        "preferred_decoration_mode = server",
        *compositor_keys.get("core", []),
        "",
        "# Our shell replaces Wayfire's own panel and dock.",
        "[autostart]",
        "autostart_wf_shell = false",
    ]
    for entry in arguments.autostart:
        name, separator, command = entry.partition("=")
        if not separator or not command:
            fail(f'--autostart "{entry}" must have the form NAME=COMMAND')
        lines.append(f"{name} = {command}")
    for section in sections:
        lines += [""] + section

    text = "\n".join(lines) + "\n"
    if arguments.extra is not None:
        text += "\n" + arguments.extra.read_text()
    if own_text is not None:
        text += f"\n# The user's own, from {own}\n" + own_text

    arguments.output.parent.mkdir(parents=True, exist_ok=True)
    # Wayfire reloads the file as soon as it changes; written in place, it
    # could read half of it, and a half-read config has crashed it. A
    # reconfigure started while another runs writes its own copy too.
    unfinished = arguments.output.with_name(f"{arguments.output.name}.{os.getpid()}.new")
    unfinished.write_text(text)
    os.replace(unfinished, arguments.output)
    print(f"wrote {arguments.output} (theme: {theme_dir.name}, plugins: {len(plugins)})")


if __name__ == "__main__":
    main()
