"""Builds the Snow Leopard theme from the unpacked OS X 10.6 installer.

    python make_snow_leopard_theme.py WORK OUTPUT/snow-leopard

WORK holds root/ (the installer's files), artwork/ (its decoded pictures) and
coreui-colors.json.

10.6 and 10.9 share most of their measures, so the theme starts as what
make_theme.py writes for 10.9, and this file holds what 10.6 does otherwise:
its own pictures, its title bar, menu bar, dock glass and controls, and no
pictures for what it did not have (Launchpad, Mission Control, notifications).

What the pictures do not tell (the dock's perspective, the shadows, the
overview's veil, which picture is which button) was measured on screenshots
of 10.6 itself in a virtual machine, in front of plain black, white and grey.
Not seen there, for want of a graphics card: the menu bar's translucency; it
is drawn with the picture the installer has for it.

10.6 has its pictures in one size only; enlarge.py makes the others.
"""

import argparse
import copy
import re
import shutil
import tomllib
from pathlib import Path

import make_theme
from make_theme import displayed_grey, fail
from older_gamma import displayed
from PIL import Image, ImageDraw

THEME = "Snow Leopard"
SHARED_NAME = "SnowLeopard"  # of the icon, pointer and sound themes

# --- The window's frame ---------------------------------------------------------
# Picture numbers in ArtFile.bin (the "regularwin" title bar controls).
BUTTON_PICTURES = {
    "close": {"normal": 3156, "hover": 3157, "pressed": 3153, "inactive": 3148, "disabled": 3145},
    "minimize": {"normal": 3116, "hover": 3251, "pressed": 3247, "inactive": 3237, "disabled": 3231},
    "maximize": {"normal": 3260, "hover": 3259, "pressed": 3256, "inactive": 3240, "disabled": 3234},
}

# Entries of CoreUI's colour table: the bar's top, its bottom, the line under it.
TITLE_BAR = {"": (167, 253, 250), "_inactive": (244, 254, 252)}
TITLE_BAR_HIGHLIGHT = 251

# --- Shared art -----------------------------------------------------------------
SHARED_PICTURES = {
    "panel-background": 116,
    "panel-background-translucent": 102,
    "panel-title-highlight": 114,
    "panel-logo": 61,
    "panel-logo-highlighted": 62,
}
MENU_HIGHLIGHT_TAGS = "menu-selection"

# --- Controls -------------------------------------------------------------------
# Where 10.6 has another picture than 10.9 for a control.
CONTROL_PICTURES = {
    **{name: tags for name, tags in make_theme.CONTROL_PICTURES.items() if not name.startswith("toolbar-segments")},
    "progress-track": "progressindicator-determinate-inset-regular-track",
    "progress-fill": "progressindicator-active-blue-determinate-horizontal-inset-regular",
    "tab": "tabs-clear-horizontal-regular",
    "tab-pressed": "tabs-clear-horizontal-pressed-regular",
    "tab-selected": "tabs-active-blue-horizontal-regular",
    # There is none for it pressed.
    "tab-selected-pressed": "tabs-active-blue-horizontal-regular",
    "tab-disabled": "tabs-clear-disabled-horizontal-regular",
    # Pressed, a pop-up button turns blue; there is no grey one.
    "popup-pressed": "popup-blue-pressed-regular-rightsidebutton",
    "tool-button": "segment-active-clear-fortexture-regular",
    "tool-button-pressed": "segment-clear-fortexture-pressed-regular",
    "tool-button-disabled": "segment-clear-fortexture-inactive-regular",
}
# A disabled one is drawn at half its opacity, like the round segments, which
# have a picture for it.
FADED_CONTROLS = ["tool-button-disabled"]
# Pictures with clear rows or columns around them that would count as the control's edge.
TRIMMED_CONTROLS = ["progress-fill", "tool-button", "tool-button-pressed", "tool-button-disabled"]

# --- Dock -----------------------------------------------------------------------
DOCK_PICTURES = {
    **make_theme.DOCK_PICTURES,
    # The glass, with the curved light across it, and its front edge.
    "scurve-m": "dock-surface",
    "frontline": "dock-front",
}
# Measured at icons of 32, 48, 64, 96 and 128 points, short docks and long.
DOCK_MEASURES = {
    "base": [0.2, 6], "end_padding": [0.55, -1], "end_trim": 4,
    # 64 points also on a screen 800 high.
    "compact_icon_size": None, "compact_up_to_height": None,
}
DOCK_SHELF_MEASURES = {
    "height_above_base": [0.475, 1.9], "perspective": 0.00096, "clear_above": 0.5, "clear_beside": 0,
    "outline": None, "outline_width": None,
}
# Sharp and even, unlike 10.9's.
DOCK_REFLECTION = {"opacity": 0.2, "blur": 0, "contrast": 1, "brightness": 0}
DOCK_SEPARATOR_MEASURES = {"bottom": 2, "top_gap": 3}

# --- Measured on the screen -------------------------------------------------------
WINDOW_SHADOW = {
    "color": "#0000007d", "blur_radius": 33, "offset": [0, 15],
    "color_inactive": "#0000006e", "blur_radius_inactive": 17, "offset_inactive": [0, 10],
}
WINDOW_BUTTONS = {"spacing": 7, "edge_inset": 8}
# Empty rows on top of the buttons' pictures; the title bar centres the whole.
BUTTON_ROWS_ABOVE = 2
# Exposé darkens the middle of the desktop less than its sides.
OVERVIEW_VEIL = {"stage_veil": "#0000004c", "stage_veil_edge": "#000000bd"}
# A joined tool bar and the title bar above it share one gradient; the title
# bar's part of it, of the usual 54 points.
TITLE_BAR_SHARE = 0.41
SCROLL_THUMB_PIECES = ["ecsbl_thumb_top", "ecsbl_thumb_center", "ecsbl_thumb_bottom"]
# The light's edge towards the front, from the shelf's front to its back.
FRONT_LINE_PICTURE = "frontline"

OVERVIEW_PICTURES = {
    "selection": "expose-window-selection-big",
    "desktop-close": "closebox",
    "desktop-close-pressed": "closebox_pressed",
}

# --- Status pictures and dialogs --------------------------------------------------
AIRPORT_PICTURES = f"{make_theme.MENU_EXTRAS}/AirPort.menu/Contents/Resources"
BLUETOOTH_PICTURES = f"{make_theme.MENU_EXTRAS}/Bluetooth.menu/Contents/Resources"
STATUS_PICTURES = {
    name: source.replace(make_theme.WIFI_PICTURES, AIRPORT_PICTURES)
    for name, source in make_theme.STATUS_PICTURES.items()
} | {
    "bluetooth-active": f"{BLUETOOTH_PICTURES}/BlueTooth_Idle.pdf",
    "bluetooth-disabled": f"{BLUETOOTH_PICTURES}/BlueTooth_Off.pdf",
}
DIALOG_PICTURES = {
    "system-shutdown": "ShutDown.png",
    "system-reboot": "Restart.tif",
    "system-log-out": "LogOut.png",
    "system-suspend": "Sleep.tif",
}
ABOUT_PICTURE = "MacOSX.tif"

DEFAULT_DESKTOP_PICTURE = "Aurora.jpg"

HEADER = re.compile(r"^\[([^\[\]]+)\]", re.M)


# --- Pictures -------------------------------------------------------------------

def take(source, target):
    if not source.is_file():
        fail(f"{source} is missing")
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)


def take_displayed(source, target):
    """Copies a picture as 10.6 shows it: its colours are for a gamma of 1.8."""
    take(source, target)
    displayed(Image.open(target)).save(target)


def tagged(artwork_dir, tags):
    """The control picture with exactly these tags ("NUMBER-tags.png")."""
    matches = [path for path in (artwork_dir / "artfile-1x").glob(f"*-{tags}.png")
               if path.name.split("-", 1)[1] == f"{tags}.png"]
    if len(matches) != 1:
        fail(f"expected one picture tagged {tags}, found {len(matches)}")
    return matches[0]


def make_frame_pictures(artwork_dir, images):
    """The window's buttons; returns their size."""
    by_number = {image["index"]: image for image in make_theme.load_json(artwork_dir / "artfile-1x/index.json")["images"]}
    sizes = set()
    for button, states in BUTTON_PICTURES.items():
        for state, number in states.items():
            take_displayed(artwork_dir / "artfile-1x" / by_number[number]["file"], images / f"{button}-{state}.png")
            sizes.add((by_number[number]["width"], by_number[number]["height"]))
    if len(sizes) != 1:
        fail(f"the button pictures are not all the same size: {sorted(sizes)}")
    width, height = sizes.pop()
    # They sit a pixel below the middle of the title bar.
    for button, states in BUTTON_PICTURES.items():
        for state in states:
            target = images / f"{button}-{state}.png"
            lower = Image.new("RGBA", (width, height + BUTTON_ROWS_ABOVE))
            lower.paste(Image.open(target), (0, BUTTON_ROWS_ABOVE))
            lower.save(target)
    return width, height + BUTTON_ROWS_ABOVE


def make_control_pictures(artwork_dir, images):
    controls = images / "controls"
    for name, tags in CONTROL_PICTURES.items():
        take_displayed(tagged(artwork_dir, tags), controls / f"{name}.png")
    for name in TRIMMED_CONTROLS:
        picture = Image.open(controls / f"{name}.png").convert("RGBA")
        # The faint light under a button is not part of it either.
        body = picture.getchannel("A").point(lambda alpha: 255 if alpha > 64 else 0).getbbox()
        rows = picture.crop((0, body[1], picture.width, body[3]))
        rows.save(controls / f"{name}.png")
    for name in FADED_CONTROLS:
        picture = Image.open(controls / f"{name}.png").convert("RGBA")
        picture.putalpha(picture.getchannel("A").point(lambda alpha: alpha // 2))
        picture.save(controls / f"{name}.png")
    plain = Image.open(controls / "button.png").convert("RGBA")
    first_row, last_row = plain.getchannel("A").getbbox()[1::2]
    for name in make_theme.CONTROL_BUTTON_BOX_PICTURES:
        picture = Image.open(controls / f"{name}.png").convert("RGBA")
        picture.crop((0, first_row, picture.width, last_row)).save(controls / f"{name}-box.png")


def make_dock_pictures(resources, images):
    for original, name in DOCK_PICTURES.items():
        source = resources / f"{original}.png"
        copy = take_displayed if "icc_profile" in Image.open(source).info else take
        copy(source, images / f"{name}.png")

    # Both lights are drawn in a box of the same height.
    large, small = (Image.open(images / f"{name}.png").convert("RGBA")
                    for name in ("dock-indicator", "dock-indicator-small"))
    boxed = Image.new("RGBA", (small.width, large.height))
    boxed.paste(small, (0, (large.height - small.height) // 2))
    boxed.save(images / "dock-indicator-small.png")

    pieces = [Image.open(resources / f"{name}.png").convert("RGBA") for name in SCROLL_THUMB_PIECES]
    joined = Image.new("RGBA", (pieces[0].width, sum(piece.height for piece in pieces)))
    top = 0
    for piece in pieces:
        joined.paste(piece, (0, top))
        top += piece.height
    joined.crop(joined.getbbox()).save(images / "dock-folder-scroll-thumb.png")


def make_overview_pictures(resources, images):
    for name, original in OVERVIEW_PICTURES.items():
        take(resources / f"{original}.png", images / "window_overview" / f"{name}.png")
    # 10.6 adds desktops in System Preferences; ours are added here: a plain plus.
    for density, suffix in ((1, ""), (2, "@2x")):
        plus = Image.new("RGBA", (24 * density, 24 * density))
        draw = ImageDraw.Draw(plus)
        for box in ((10, 2, 14, 22), (2, 10, 22, 14)):
            left, top, right, bottom = (side * density for side in box)
            draw.rectangle((left, top, right - 1, bottom - 1), fill="#ffffff")
        plus.save(images / "window_overview" / f"desktop-add{suffix}.png")


def copy_desktop_pictures(source, target):
    """All of them side by side: 10.6 has them in folders by subject."""
    target.mkdir(parents=True, exist_ok=True)
    for picture in sorted(source.rglob("*.jpg")):
        if not any(part.startswith(".") for part in picture.relative_to(source).parts):
            shutil.copyfile(picture, target / picture.name)
    if not (target / DEFAULT_DESKTOP_PICTURE).is_file():
        fail(f"{DEFAULT_DESKTOP_PICTURE} is missing in {source}")


# --- theme.toml -----------------------------------------------------------------

def table_grey(colors, number, opacity=1.0):
    """A grey of CoreUI's table as a screen shows it, #rrggbb unless translucent."""
    shown = displayed_grey(colors[number]["red"], opacity)
    return shown[:7] if opacity == 1.0 else shown


def between(first, second, share):
    levels = ((int(first[at:at + 2], 16), int(second[at:at + 2], 16)) for at in (1, 3, 5))
    return "#" + "".join(f"{round(start + (end - start) * share):02x}" for start, end in levels)


def title_bar_values(colors):
    """([window.titlebar], [controls.tool_bar]): a joined tool bar carries
    the title bar's gradient on."""
    white = colors[TITLE_BAR_HIGHLIGHT]
    highlight = [make_theme.hex_with_opacity(white)]
    bar, tool_bar = {}, {}
    for state, numbers in TITLE_BAR.items():
        top, bottom, line = (table_grey(colors, number) for number in numbers)
        joint = between(top, bottom, TITLE_BAR_SHARE)
        bar[f"background{state}"] = {"gradient": [top, bottom]}
        bar[f"background_joined{state}"] = {"gradient": [top, joint]}
        bar[f"separator{state}"] = [line]
        bar[f"highlight{state}"] = highlight
        tool_bar[f"fill{state}"] = [joint, bottom]
        tool_bar[f"bottom_line{state}"] = line
    return bar, tool_bar


def front_of_shelf(resources):
    """The dark line on the glass's front edge and the bright rows under it."""
    picture = Image.open(resources / f"{FRONT_LINE_PICTURE}.png").convert("RGBA")
    rows = ["#" + "".join(f"{value:02x}" for value in picture.getpixel((picture.width // 2, y)))
            for y in range(picture.height)]
    return {"line": rows[0], "line_height": 1, "face": rows[:0:-1], "face_height": len(rows) - 1}


def own_values(colors, resources, images):
    """What 10.6 has other than 10.9. None takes a value away."""
    bar, tool_bar = title_bar_values(colors)
    indicator = Image.open(images / "dock-indicator.png")
    small_indicator = Image.open(images / "dock-indicator-small.png")
    scroll_thumb = Image.open(images / "dock-folder-scroll-thumb.png")
    checkbox = Image.open(images / "controls" / "checkbox-off.png")
    banner = {"color": "#1e1e1ee0", "radius": 8, "border": {"color": "#ffffff40", "width": 1}}
    return {
        "theme": {"name": THEME, "description": "The look of Mac OS X 10.6 Snow Leopard."},
        "window": {
            "titlebar": bar,
            "buttons": WINDOW_BUTTONS,
            "shadow": WINDOW_SHADOW,
            # Only the top corners are round.
            "frame": {"bottom_corner_radius": 0},
        },
        "panel": {
            "background_translucent": {"image": "images/panel-background-translucent.png"},
            "separator": ["#00000080"],
            # The picture has its own light row.
            "highlight": None,
            "status": {"gaps": None},
        },
        "app_store": tomllib.loads(make_theme.APP_STORE_STAND_INS),
        # iTunes' pictures of 10.6 are other ones; Bandstand draws itself from [controls].
        "music": None,
        "theme_installer": {
            "drop_well_picture": f"share/icons/{SHARED_NAME}/128x128/devices/media-optical.png"},
        "notifications": {
            # 10.6 had none; plain ones, for setups that switch them on.
            "list": {name: None for name in ("close_image", "close_pressed_image", "unread_image")}
            | {"section_background": {"color": "#00000040"}},
            "banner": {"backgrounds": [banner] * 3, "background_margins": None,
                       "title_color": "#ffffff", "text_color": "#ffffffd0"},
        },
        "app_grid": {"search": {
            "background": {"color": "#00000060", "radius": 13, "border": {"color": "#ffffff60", "width": 1}},
            "icon": None, "icon_inset": None, "text_left": 13}},
        # Exposé: the windows spread out over the darkened desktop.
        "window_overview": {
            "backdrop": {"color": "#000000"},
            "stage_scale": 1.0, "stage_top_share": None, "stage_shadow": None, **OVERVIEW_VEIL,
            "group_icon_shadow": None,
            "windows_top_share": 0.17, "windows_bottom_share": 0.86,
        },
        "dock": {
            **DOCK_MEASURES,
            "shelf": {"surface_image": "images/dock-surface.png", "front_image": "images/dock-front.png",
                      **front_of_shelf(resources), **DOCK_SHELF_MEASURES},
            "separator": DOCK_SEPARATOR_MEASURES,
            "reflection": DOCK_REFLECTION,
            "indicator": {"width": indicator.width, "height": indicator.height, "small_width": small_indicator.width},
            "folder": {"grid": {"scroll_bar_width": scroll_thumb.width, "scroll_bar_slice": scroll_thumb.width // 2}},
        },
        "icons": {"theme": SHARED_NAME},
        "cursors": {"theme": SHARED_NAME},
        "sounds": {"pack": SHARED_NAME},
        "controls": {
            "highlight_color": "#3875d7",
            "tool_bar": tool_bar,
            "selected_item": {"fill": ["#5c93d5", "#1c5cb3"], "top_line": "#4580c8", "bottom_line": "#1c5cb3"},
            "checkbox": {"size": list(checkbox.size)},
            "radio": {"size": list(checkbox.size)},
            # The arrows sit further left than 10.9's.
            "popup_button": {"slice": [5, 18, 7, 6]},
            # Black on Aqua blue.
            "tabs": {"selected_text_color": "#000000"},
        },
        "desktop": {"background": {
            "image": f"{make_theme.THEME_DESKTOP_PICTURES}/{DEFAULT_DESKTOP_PICTURE}", "fit": "cover"}},
    }


def laid_over(below, above, tables, path=()):
    """`above` over `below`: tables key by key, a value written inline as a whole."""
    result = copy.copy(below)
    for key, value in above.items():
        here = (*path, key)
        if value is None:
            result.pop(key, None)
        elif isinstance(value, dict) and isinstance(result.get(key), dict) and (
                here in tables or any(table[:len(here)] == here for table in tables)):
            result[key] = laid_over(result[key], value, tables, here)
        else:
            result[key] = value
    return result


def written(value):
    """A value as TOML, tables inline."""
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, str):
        escaped = value.replace("\\", "\\\\").replace('"', '\\"')
        return f'"{escaped}"'
    if isinstance(value, list):
        return "[" + ", ".join(map(written, value)) + "]"
    if isinstance(value, dict):
        return "{ " + ", ".join(f"{key_text(key)} = {written(one)}" for key, one in value.items()) + " }"
    return repr(value)


def key_text(key):
    return key if re.fullmatch(r"[A-Za-z0-9_-]+", key) else written(key)


def theme_text(values, tables, path=()):
    """The tables Sea Lion's file gives a header get one here too, so that
    updates.py finds them; the others stay inline."""
    lines, below = [], []
    for key, value in values.items():
        here = (*path, key)
        if isinstance(value, dict) and any(table[:len(here)] == here for table in tables):
            below.append(theme_text(value, tables, here))
        else:
            lines.append(f"{key_text(key)} = {written(value)}\n")
    header = f"\n[{'.'.join(map(key_text, path))}]\n" if path and lines else ""
    return header + "".join(lines) + "".join(below)


def header_path(header):
    return tuple(tomllib.loads(f"[{header}]\n") and _keys_of(tomllib.loads(f"[{header}]\n")))


def _keys_of(table):
    keys = []
    while table:
        key, table = next(iter(table.items()))
        keys.append(key)
    return keys


def build_theme_text(colors, button_size, status_icons, dialog_icons, resources, images):
    text = make_theme.build_theme_text(colors, button_size, status_icons, dialog_icons, [])
    tables = {header_path(header) for header in HEADER.findall(text)}
    values = laid_over(tomllib.loads(text), own_values(colors, resources, images), tables)
    return ("# The Snow Leopard theme, made by the Theme Installer.\n"
            "# docs/themes/ describes every key.\n" + theme_text(values, tables))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("work", type=Path, help="the work folder: root/, artwork/ and coreui-colors.json")
    parser.add_argument("output", type=Path, help="theme directory to create")
    arguments = parser.parse_args()

    root = arguments.work / "root"
    artwork = arguments.work / "artwork"
    resources = root / make_theme.DOCK_RESOURCES
    images = arguments.output / "images"
    images.mkdir(parents=True, exist_ok=True)
    colors = {color["number"]: color
              for color in make_theme.load_json(arguments.work / "coreui-colors.json")["colors"]}

    button_size = make_frame_pictures(artwork, images)
    for name, entry in SHARED_PICTURES.items():
        take_displayed(artwork / "sartfile" / f"{entry:03d}-1x.png", images / f"{name}.png")
    take_displayed(tagged(artwork, MENU_HIGHLIGHT_TAGS), images / "menu-highlight.png")
    make_control_pictures(artwork, images)
    make_dock_pictures(resources, images)
    make_overview_pictures(resources, images)
    copy_desktop_pictures(root / make_theme.DESKTOP_PICTURES, arguments.output / make_theme.THEME_DESKTOP_PICTURES)
    make_theme.copy_typeface(root, arguments.output / make_theme.THEME_FONTS)
    status_icons = make_theme.make_status_pictures(root, images, STATUS_PICTURES)
    make_theme.make_volume_display_pictures(root, images)
    dialog_icons = make_theme.make_dialog_pictures(root, images, DIALOG_PICTURES)
    Image.open(root / make_theme.DIALOG_PICTURES_DIR / ABOUT_PICTURE).convert("RGBA").save(images / "about.png")

    (arguments.output / "theme.toml").write_text(
        build_theme_text(colors, button_size, status_icons, dialog_icons, resources, images))
    print(f"wrote {arguments.output}/theme.toml and {len(list(images.rglob('*.png')))} pictures")


if __name__ == "__main__":
    main()
