"""Builds the Mojave Light and Mojave Dark themes from macOS 10.14 artwork.

    python make_mojave_theme.py WORK OUTPUT/mojave --variant light
    python make_mojave_theme.py WORK OUTPUT/mojave-dark --variant dark --light-theme OUTPUT/mojave

WORK holds the unpacked installer under root/ and the decoded .car catalogues
under artwork/ (created by carfile.py via import_theme.py). Unlike Mavericks,
macOS 10.14 Mojave stores system interface artwork in CoreUI .car archives
(SystemAppearance.car, DarkAppearance.car, VibrantLightAppearance.car,
VibrantDarkAppearance.car), dynamic wallpapers in Mojave.heic, flat 2D dock
geometry, circular running indicators, and a slide-over Notification Center.
"""

import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

import carfile
import make_dark_theme
import make_theme

LIGHT_ICON_THEME = "Mojave"
DARK_ICON_THEME = "MojaveDark"
SOUND_THEME_NAME = "Mojave"

SYSTEM_APPEARANCE_RESOURCES = "System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources"
CORETYPES_RESOURCES = "System/Library/CoreServices/CoreTypes.bundle/Contents/Resources"
DOCK_RESOURCES = "System/Library/CoreServices/Dock.app/Contents/Resources"
# Mojave's Dock.app has no poof.png; the same cloud, five 128-pixel frames,
# ships with the Slideshows framework.
POOF_FRAMES = ("System/Library/PrivateFrameworks/Slideshows.framework/Versions/A/Frameworks/"
               "OpusFoundation.framework/Versions/A/Resources/OpusFoundation.bundle/poof{}.png")
MENU_EXTRAS_DIR = "System/Library/CoreServices/Menu Extras"
DESKTOP_PICTURES_DIR = "Library/Desktop Pictures"
FONTS_DIR = "System/Library/Fonts"

ICNS_PNG_TYPES = {
    b"icp4": 16,
    b"icp5": 32,
    b"icp6": 64,
    b"ic07": 128,
    b"ic08": 256,
    b"ic09": 512,
    b"ic10": 1024,
    b"ic11": 32,
    b"ic12": 64,
    b"ic13": 256,
    b"ic14": 512,
}

# Variant colour tokens used only when CoreUI's colors.json does not define an
# equivalent semantic colour entry for a specific key.
VARIANT_DEFAULTS = {
    "light": {
        "theme_name": "Mojave",
        "description": "The look of macOS 10.14 Mojave.",
        "icon_theme": LIGHT_ICON_THEME,
        "wallpaper": "Mojave Day.jpg",
        "kvantum_base": "KvMojaveLight",
        "dark": False,
        "accent": "#0a60ff",
        "accent_inactive": "#808080",
        "accent_text": "#ffffff",
        "titlebar_top": "#ececec",
        "titlebar_bottom": "#e0e0e0",
        "titlebar_inactive_top": "#f6f6f6",
        "titlebar_inactive_bottom": "#f1f1f1",
        "titlebar_separator": "#b8b8b8",
        "titlebar_separator_inactive": "#d5d5d5",
        "titlebar_highlight": "#ffffffa6",
        "titlebar_highlight_inactive": "#ffffff80",
        "title_color": "#262626",
        "title_color_inactive": "#26262678",
        "window_bg": "#ececec",
        "base_bg": "#ffffff",
        "text": "#1d1d1f",
        "secondary_text": "#6e6e73",
        "disabled_text": "#00000059",
        "border": "#c6c6c8",
        "toolbar_top": "#e0e0e0",
        "toolbar_bottom": "#d4d4d4",
        "toolbar_inactive_top": "#f1f1f1",
        "toolbar_inactive_bottom": "#ebebeb",
        "toolbar_line": "#b4b4b4",
        "toolbar_line_inactive": "#d4d4d4",
        "panel_fill": "#f4f4f6",
        "panel_separator": "#b4b4b8",
        "window_rim_top": "#00000026",
        "window_rim_sides": "#00000042",
        "window_rim_bottom": "#00000054",
        "window_rim_inactive_top": "#0000001c",
        "window_rim_inactive_sides": "#0000002b",
        "window_rim_inactive_bottom": "#00000029",
        "window_inner_rim_lines": "",
        "panel_highlight": "#ffffff59",
        "panel_text": "#000000",
        "menu_bg": "#f4f4f6cc",
        "menu_rim": "#00000022",
        "menu_sep": "#00000018",
        "menu_arrow": "#404040",
        "dock_bg": "#f0f0f299",
        "dock_border": "#ffffff66",
        "dock_indicator": "#1d1d1fcc",
        "dock_separator": "#00000038",
        "dock_grid_bg": "#ededf0cc",
        "dock_grid_border": "#ffffff66",
        "dock_grid_label": "#1d1d1f",
        "dock_grid_title": "#1d1d1f99",
        "dock_grid_selection": "#0000001a",
        "volume_seg_fill": "#3c3c40cc",
        "volume_seg_track": "#00000028",
        "notif_list_bg": "#efeff2cc",
        "notif_list_section": "#e2e2e6c0",
        "notif_list_text": "#1d1d1f",
        "notif_list_heading": "#1d1d1f99",
        "notif_banner_bg": "#f5f5f7d4",
        "notif_banner_border": "#0000001a",
        "notif_banner_text": "#1d1d1f",
        "notif_banner_sub": "#4d4d52",
        "installer_bg": "#ececec",
        "installer_sidebar": "#e2e4e8",
        "installer_pane": "#ffffff",
        "lock_box_start": "#f2f3f5",
        "lock_box_end": "#e5e6e8",
        "button_border": "#b5b5b5",
        "button_bg": "#ffffff",
        "button_pressed": "#e2e2e4",
        "tab_selected": "#ffffff",
        "control_fill": "#d8d8dc",
        "btn_close": "#ff5f57",
        "btn_minimize": "#ffbd2e",
        "btn_maximize": "#28c940",
        "btn_inactive": "#dcdcdc",
        "btn_inactive_rim": "#b6b6b6",
        "overview_veil": "#0000002e",
        "overview_strip_bg": "#f5f5f738",
        "overview_strip_sep": "#ffffff33",
    },
    "dark": {
        "theme_name": "Mojave Dark",
        "description": "The dark look of macOS 10.14 Mojave.",
        "icon_theme": DARK_ICON_THEME,
        "wallpaper": "Mojave Night.jpg",
        "kvantum_base": "KvMojave",
        "dark": True,
        "accent": "#0a84ff",
        "accent_inactive": "#525255",
        "accent_text": "#ffffff",
        "titlebar_top": "#3e3f41",
        "titlebar_bottom": "#363739",
        "titlebar_inactive_top": "#2c2d2e",
        "titlebar_inactive_bottom": "#292a2b",
        "titlebar_separator": "#18191a",
        "titlebar_separator_inactive": "#1c1d1e",
        "titlebar_highlight": "#ffffff14",
        "titlebar_highlight_inactive": "#ffffff12",
        "title_color": "#ffffffe0",
        "title_color_inactive": "#ffffff66",
        "window_bg": "#323232",
        "base_bg": "#1e1e1e",
        "text": "#ffffffeb",
        "secondary_text": "#98989d",
        "disabled_text": "#ffffff55",
        "border": "#48484a",
        "toolbar_top": "#363739",
        "toolbar_bottom": "#2e2f31",
        "toolbar_inactive_top": "#292a2b",
        "toolbar_inactive_bottom": "#252627",
        "toolbar_line": "#1a1b1c",
        "toolbar_line_inactive": "#1e1f20",
        "panel_fill": "#1c1c1e",
        "panel_separator": "#0a0a0b",
        "window_rim_top": "#00000059",
        "window_rim_sides": "#00000099",
        "window_rim_bottom": "#000000b3",
        "window_rim_inactive_top": "#00000073",
        "window_rim_inactive_sides": "#00000066",
        "window_rim_inactive_bottom": "#00000080",
        "window_inner_rim_lines": 'inner_rim          = ["#ffffff38", "#ffffff2e", "#ffffff29"]\ninner_rim_inactive = ["#ffffff24", "#ffffff1c", "#ffffff18"]\n',
        "panel_highlight": "#ffffff18",
        "panel_text": "#ffffff",
        "menu_bg": "#2a2a2ea8",
        "menu_rim": "#ffffff26",
        "menu_sep": "#ffffff1c",
        "menu_arrow": "#cccccc",
        "dock_bg": "#36363b96",
        "dock_border": "#ffffff1f",
        "dock_indicator": "#ffffffd9",
        "dock_separator": "#ffffff40",
        "dock_grid_bg": "#262629cc",
        "dock_grid_border": "#ffffff29",
        "dock_grid_label": "#ffffff",
        "dock_grid_title": "#ffffff99",
        "dock_grid_selection": "#ffffff24",
        "volume_seg_fill": "#ffffffa6",
        "volume_seg_track": "#00000080",
        "notif_list_bg": "#242426cc",
        "notif_list_section": "#323236c8",
        "notif_list_text": "#ffffffeb",
        "notif_list_heading": "#ffffff99",
        "notif_banner_bg": "#2c2c2ed4",
        "notif_banner_border": "#ffffff24",
        "notif_banner_text": "#ffffff",
        "notif_banner_sub": "#c7c7cc",
        "installer_bg": "#2b2b2e",
        "installer_sidebar": "#232326",
        "installer_pane": "#1e1e20",
        "lock_box_start": "#2c2c2e",
        "lock_box_end": "#232325",
        "button_border": "#555558",
        "button_bg": "#48484a",
        "button_pressed": "#5e5e62",
        "tab_selected": "#5c5c60",
        "control_fill": "#3a3a3c",
        "btn_close": "#ff5f57",
        "btn_minimize": "#ffbd2e",
        "btn_maximize": "#28c940",
        "btn_inactive": "#525254",
        "btn_inactive_rim": "#3a3a3c",
        "overview_veil": "#0000004d",
        "overview_strip_bg": "#1c1c1e66",
        "overview_strip_sep": "#ffffff1f",
    },
}


def fail(message):
    sys.exit(f"make_mojave_theme: {message}")


def parse_hex_rgba(value):
    """Parses #rrggbb or #rrggbbaa into a 4-tuple (r, g, b, a)."""
    text = value.lstrip("#")
    if len(text) == 6:
        text += "ff"
    return tuple(int(text[i:i + 2], 16) for i in (0, 2, 4, 6))


def opaque_hex(color_hex, bg_hex):
    """Alpha-composites color_hex over bg_hex and returns 6-digit #rrggbb."""
    r, g, b, a = parse_hex_rgba(color_hex)
    if a >= 255:
        return f"#{r:02x}{g:02x}{b:02x}"
    br, bg_, bb, _ = parse_hex_rgba(bg_hex)
    cr = round((r * a + br * (255 - a)) / 255)
    cg = round((g * a + bg_ * (255 - a)) / 255)
    cb = round((b * a + bb * (255 - a)) / 255)
    return f"#{cr:02x}{cg:02x}{cb:02x}"


class CarCatalog:
    """Queries decoded CoreUI .car assets (`index.json`, `colors.json`, PNGs)."""

    def __init__(self, directory):
        self.directory = Path(directory)
        self.entries = []
        self.colors = {}
        index_path = self.directory / "index.json"
        if index_path.is_file():
            raw_index = json.loads(index_path.read_text())
            self.entries = raw_index.get("renditions", []) if isinstance(raw_index, dict) else raw_index
        colors_path = self.directory / "colors.json"
        if colors_path.is_file():
            raw_colors = json.loads(colors_path.read_text())
            if isinstance(raw_colors, dict):
                # colors.json from carfile.py is {"0": {name: "#rrggbbaa"}, ...}.
                for key, val in raw_colors.items():
                    if isinstance(val, dict):
                        self.colors.update(val)
                    elif isinstance(val, str):
                        self.colors[key] = val
        self._colors_lower = {k.lower(): v for k, v in self.colors.items()}

    def color(self, candidates, fallback=None):
        """Looks up a CoreUI colour name (case-insensitive exact then substring)."""
        for name in candidates:
            low = name.lower()
            if low in self._colors_lower:
                return self._colors_lower[low]
        for name in candidates:
            low = name.lower()
            for key, value in self._colors_lower.items():
                if low in key:
                    return value
        return fallback

    def find(self, patterns, state=None, value=None, presentation=None, dim1=None,
             max_size=None, min_size=None, appearance=None):
        """Returns matching renditions sorted by preference."""
        regexes = [re.compile(pat, re.IGNORECASE) for pat in patterns]
        matches = []
        for entry in self.entries:
            rel_file = entry.get("file")
            if not rel_file:
                continue
            path = self.directory / rel_file
            if not path.is_file():
                continue
            label = " ".join(
                str(entry.get(k, ""))
                for k in ("source_name", "name", "file")
            )
            if not any(rx.search(label) for rx in regexes):
                continue
            w = int(entry.get("width", 0))
            h = int(entry.get("height", 0))
            if w <= 0 or h <= 0:
                continue
            e_state = entry.get("state", entry.get("theme_state"))
            e_value = entry.get("value", entry.get("theme_value"))
            e_pres = entry.get("presentation", entry.get("theme_presentation_state"))
            e_dim1 = entry.get("dim1")
            if state is not None and e_state != state:
                continue
            if value is not None and e_value != value:
                continue
            if presentation is not None and e_pres != presentation:
                continue
            if dim1 is not None and e_dim1 != dim1:
                continue
            if appearance is not None:
                app_name = str(entry.get("appearance", "")).lower()
                if appearance.lower() not in app_name:
                    continue
            scale = max(1, int(entry.get("scale", 1)))
            lw, lh = w / scale, h / scale
            if max_size is not None and (lw > max_size or lh > max_size):
                continue
            if min_size is not None and (lw < min_size or lh < min_size):
                continue
            matches.append(entry)
        return matches

    def best_pair(self, patterns, state=None, value=None, presentation=None, dim1=None,
                  max_size=None, min_size=None, appearance=None):
        """Returns (img_1x, img_2x) PIL RGBA images for highest-priority pattern, or None."""
        matches = []
        for pattern in patterns:
            matches = self.find(
                [pattern], state=state, value=value, presentation=presentation, dim1=dim1,
                max_size=max_size, min_size=min_size, appearance=appearance,
            )
            if matches:
                break
        if not matches:
            return None
        by_scale = {}
        for entry in matches:
            s = max(1, int(entry.get("scale", 1)))
            if s not in by_scale:
                by_scale[s] = Image.open(self.directory / entry["file"]).convert("RGBA")
        img1 = by_scale.get(1)
        img2 = by_scale.get(2)
        if img1 is None and img2 is not None:
            w, h = max(1, img2.width // 2), max(1, img2.height // 2)
            img1 = img2.resize((w, h), Image.LANCZOS)
        elif img2 is None and img1 is not None:
            img2 = img1.resize((img1.width * 2, img1.height * 2), Image.LANCZOS)
        return img1, img2


def save_pair(img1, img2, target_base):
    """Saves a 1x and @2x PNG pair with an exact 2:1 pixel ratio."""
    target_base = Path(target_base)
    target_base.parent.mkdir(parents=True, exist_ok=True)
    im2 = img2.convert("RGBA")
    if im2.width > 1 and im2.height > 1 and (im2.width % 2 or im2.height % 2):
        w2 = max(2, im2.width - (im2.width % 2))
        h2 = max(2, im2.height - (im2.height % 2))
        im2 = im2.resize((w2, h2), Image.LANCZOS)
    im1 = img1.convert("RGBA")
    expected_1x = (max(1, im2.width // 2), max(1, im2.height // 2))
    if im1.size != expected_1x:
        im1 = im2.resize(expected_1x, Image.LANCZOS)
    im1.save(target_base.with_suffix(".png"))
    im2.save(target_base.parent / f"{target_base.stem}@2x.png")


def tint_mask(image, hex_color):
    """Replaces RGB with hex_color while scaling existing alpha channel."""
    r, g, b, a_mul = parse_hex_rgba(hex_color)
    rgba = image.convert("RGBA")
    alpha = rgba.getchannel("A")
    if a_mul < 255:
        alpha = alpha.point(lambda p: round(p * a_mul / 255))
    tinted = Image.new("RGBA", rgba.size, (r, g, b, 0))
    tinted.putalpha(alpha)
    return tinted


def extract_icns_image(icns_path, wanted_size=128):
    """Reads the closest PNG element >= wanted_size from an .icns file."""
    if not icns_path.is_file():
        return None
    data = icns_path.read_bytes()
    best = None
    best_size = 0
    pos = 8
    while pos + 8 <= len(data):
        kind = data[pos:pos + 4]
        length = int.from_bytes(data[pos + 4:pos + 8], "big")
        if length < 8:
            break
        payload = data[pos + 8:pos + length]
        sz = ICNS_PNG_TYPES.get(kind, 0)
        if sz and payload.startswith(b"\x89PNG\r\n\x1a\n"):
            if sz >= wanted_size and (best is None or sz < best_size):
                best = payload
                best_size = sz
            elif best is None or sz > best_size:
                best = payload
                best_size = sz
        pos += length
    if best is not None:
        from io import BytesIO
        return Image.open(BytesIO(best)).convert("RGBA")
    if shutil.which("icns2png") is None:
        return None
    with tempfile.TemporaryDirectory() as td:
        subprocess.run(["icns2png", "-x", "-o", td, str(icns_path)], capture_output=True, text=True)
        candidates = []
        for pic in Path(td).glob("*.png"):
            m = re.search(r"_(\d+)x(\d+)x32\.png$", pic.name)
            if m and m.group(1) == m.group(2):
                candidates.append((int(m.group(1)), pic))
        if not candidates:
            return None
        ge = [c for c in candidates if c[0] >= wanted_size]
        chosen = min(ge, key=lambda c: c[0]) if ge else max(candidates, key=lambda c: c[0])
        with Image.open(chosen[1]) as im:
            return im.convert("RGBA")


def find_icon_asset(root, names, size_1x):
    """Finds a PNG/TIFF/PDF/ICNS asset in unpacked macOS directories and scales to (1x, 2x)."""
    for rel in names:
        path = root / rel
        if not path.is_file():
            continue
        suffix = path.suffix.lower()
        img = None
        if suffix == ".icns":
            img = extract_icns_image(path, size_1x * 2)
        elif suffix == ".pdf" and shutil.which("pdftocairo"):
            with tempfile.TemporaryDirectory() as scratch:
                out_base = Path(scratch) / "render"
                res = subprocess.run(
                    ["pdftocairo", "-png", "-singlefile", "-transp",
                     "-scale-to", str(size_1x * 2), str(path), str(out_base)],
                    capture_output=True, text=True,
                )
                if res.returncode == 0 and out_base.with_suffix(".png").is_file():
                    img = Image.open(out_base.with_suffix(".png")).convert("RGBA")
        elif suffix in (".png", ".tif", ".tiff"):
            img = Image.open(path).convert("RGBA")
            hidpi_path = path.with_name(f"{path.stem}@2x{path.suffix}")
            img2 = Image.open(hidpi_path).convert("RGBA") if hidpi_path.is_file() else None
            if img2 is None:
                img2 = img.resize((size_1x * 2, size_1x * 2), Image.LANCZOS)
            elif img2.size != (size_1x * 2, size_1x * 2):
                img2 = img2.resize((size_1x * 2, size_1x * 2), Image.LANCZOS)
            img1 = img if img.size == (size_1x, size_1x) else img.resize((size_1x, size_1x), Image.LANCZOS)
            return img1, img2
        if img is not None:
            img2 = img.resize((size_1x * 2, size_1x * 2), Image.LANCZOS)
            img1 = img.resize((size_1x, size_1x), Image.LANCZOS)
            return img1, img2
    return None


def make_circle_pair(size, fill_hex, rim_hex, glyph=None, glyph_hex=None):
    """Creates a crisp anti-aliased window control circle pair (1x, 2x)."""
    fr, fg, fb, fa = parse_hex_rgba(fill_hex)
    rr, rg, rb, ra = parse_hex_rgba(rim_hex)
    # Supersample 4x for smooth edges
    scale_base = size * 4
    canvas = Image.new("RGBA", (scale_base, scale_base), (0, 0, 0, 0))
    draw = ImageDraw.Draw(canvas)
    pad = 4
    draw.ellipse((pad, pad, scale_base - pad - 1, scale_base - pad - 1),
                 fill=(fr, fg, fb, fa), outline=(rr, rg, rb, ra), width=4)

    if glyph is not None and glyph_hex is not None:
        gr, gg, gb, ga = parse_hex_rgba(glyph_hex)
        cx = cy = scale_base / 2
        stroke = max(3, round(scale_base * 0.085))
        if glyph == "close":
            d = scale_base * 0.21
            draw.line((cx - d, cy - d, cx + d, cy + d), fill=(gr, gg, gb, ga), width=stroke)
            draw.line((cx - d, cy + d, cx + d, cy - d), fill=(gr, gg, gb, ga), width=stroke)
        elif glyph == "minimize":
            d = scale_base * 0.24
            draw.line((cx - d, cy, cx + d, cy), fill=(gr, gg, gb, ga), width=stroke)
        elif glyph == "maximize":
            d = scale_base * 0.19
            # Classic Mojave diagonal arrows
            draw.polygon([
                (cx - d, cy - d), (cx + d * 0.3, cy - d), (cx - d, cy + d * 0.3)
            ], fill=(gr, gg, gb, ga))
            draw.polygon([
                (cx + d, cy + d), (cx - d * 0.3, cy + d), (cx + d, cy - d * 0.3)
            ], fill=(gr, gg, gb, ga))

    img2 = canvas.resize((size * 2, size * 2), Image.LANCZOS)
    img1 = canvas.resize((size, size), Image.LANCZOS)
    return img1, img2


# Pictures that Mavernix's own apps from the App Store (the mavernix-apps
# repository) draw their Mojave design with, cut into images/apps/APP/ with the
# names the app asks for (NAME.png and NAME@2x.png); make_theme.py does the
# same for Sea Lion. An app that finds one missing draws a stand-in.
#
# A source is (catalog, name): the picture of that name in a decoded .car
# ("assets" is the system's, the others are APP_CATALOGS), or a file of the
# installed system (a .pdf, or an .icns whose largest picture is the 2x one).
APP_CATALOGS = {"app-notes": "Notes", "app-preview": "Preview", "app-font-book": "Font Book", "app-mail": "Mail", "app-music": "iTunes"}
APP_ACTIVITY_MONITOR = "Applications/Utilities/Activity Monitor.app/Contents/Resources"
APP_MAIL = "Applications/Mail.app/Contents/Resources"
MAIL_SIDEBAR = {
    "moj-box-inbox": "SidebarInbox", "moj-box-drafts": "SidebarDrafts", "moj-box-sent": "SidebarSent",
    "moj-box-trash": "SidebarTrash", "moj-box-junk": "SidebarJunk", "moj-box-archive": "SidebarArchive",
    "moj-box-outbox": "SidebarOutbox", "moj-box-flags": "SidebarFlag", "moj-folder": "SidebarFolder",
    "moj-smart": "SidebarSmartFolder", "moj-vip": "SidebarVIP",
}
APP_PICTURES = {
    "activity-monitor": {
        "moj-stop": f"{APP_ACTIVITY_MONITOR}/toolbar_stop.pdf",
        "moj-info": ("assets", "getInfo"),
        "moj-gear": ("assets", "Gear"),
    },
    "notes": {
        "moj-sidebar": ("assets", "sidebar"),
        "moj-trash": ("assets", "delete"),
        "moj-share": ("assets", "share"),
        "moj-attachments": ("app-notes", "tb_attachmentBrowser"),
        "moj-compose": ("app-notes", "tb_compose"),
        "moj-lock": ("app-notes", "tb_lock"),
        "moj-table": ("app-notes", "tb_table"),
        "moj-check": ("app-notes", "tb_checklist"),
        "moj-format": ("app-notes", "tb_format"),
        "moj-people": ("app-notes", "sf_mac_tb_collaboration"),
    },
    "preview": {
        "moj-sidebar": ("assets", "sidebar"),
        "moj-share": ("assets", "share"),
        "moj-zoomout": ("app-preview", "TB_zoomOut"),
        "moj-zoomin": ("app-preview", "TB_zoomIn"),
        "moj-highlight": ("app-preview", "TB_annotMarkupHighlightTemplate"),
        "moj-rotate": ("app-preview", "TB_rotate"),
        "moj-edit": ("app-preview", "TB_edit"),
    },
    "font-book": {
        "moj-info": ("assets", "getInfo"),
        "moj-allfonts": ("app-font-book", "fontbookSidebarAllFonts"),
        "moj-library": ("app-font-book", "fontbookSidebarLibrary"),
        "moj-collection": ("app-font-book", "fontbookSidebarCollections"),
        "moj-user": ("app-font-book", "fontbookSidebarUser"),
        "moj-computer": ("app-font-book", "sidebarComputer"),
        "moj-smart": ("app-font-book", "sidebarSmartFolder"),
        # The view buttons and the check mark have no names, only these.
        "moj-list": ("app-font-book", "FFFE1F48-45D6-4425-A36E-5BE557CD0572"),
        "moj-grid": ("app-font-book", "59DFFA25-7A0C-400F-B6EA-F62A29BE3465"),
        "moj-check": ("app-font-book", "C4EC5DFA-9C47-4EDD-BC3E-463F34206BE7"),
    },
    "mail": {
        "moj-tb-getmail": ("app-mail", "TB_Get_MailTemplate"),
        "moj-tb-reply": ("app-mail", "TB_ReplyTemplate"),
        "moj-tb-replyall": ("app-mail", "TB_Reply_AllTemplate"),
        "moj-tb-forward": ("app-mail", "TB_ForwardTemplate"),
        "moj-tb-archive": ("app-mail", "TB_ArchiveTemplate"),
        "moj-tb-junk": ("app-mail", "TB_Junk"),
        "moj-tb-move": ("app-mail", "TB_MoveTemplate"),
        **{name: f"{APP_MAIL}/{source}.icns" for name, source in MAIL_SIDEBAR.items()},
    },
    "music": {
        "moj-prev": ("app-music", "TransportPrevTemplate"),
        "moj-next": ("app-music", "TransportNextTemplate"),
        "moj-play": ("app-music", "TransportPlayTemplate"),
        "moj-pause": ("app-music", "TransportPauseTemplate"),
        "moj-airplay": ("app-music", "AirPlayAudioIconTemplate"),
        "moj-upnext": ("app-music", "UpNextIconTemplate"),
        "moj-lcd-logo": ("app-music", "LCDAppleLogo"),
        "moj-lcd-logo-dark": ("app-music", "LCDAppleLogo_dark"),
        "moj-side-albums": ("app-music", "SidebarAlbums"),
        "moj-side-artists": ("app-music", "SidebarArtists"),
        "moj-side-genius": ("app-music", "SidebarGenius"),
        "moj-side-genres": ("app-music", "SidebarGenres"),
        "moj-side-playlist": ("app-music", "SidebarPlaylist"),
        "moj-side-recent": ("app-music", "SidebarRecentlyAdded"),
        "moj-side-smart": ("app-music", "SidebarSmartPlaylist"),
        "moj-side-songs": ("app-music", "SidebarSongs"),
    },
}


def rendition_name(entry):
    """A rendition's picture name: its source file's, without extension or density."""
    name = Path(entry.get("source_name") or "").name
    for ending in (".pdf", ".png", "@1x", "@2x", "@3x"):
        name = name.removesuffix(ending)
    return name


def catalog_pictures(catalog, name, variant):
    """{1: path, 2: path}: the bitmaps of picture `name` in `catalog`, of the
    variant's appearance if it has its own, else of the system's."""
    found = {}
    for entry in catalog.entries:
        scale = entry.get("scale")
        if scale in (1, 2) and entry.get("file") and rendition_name(entry) == name:
            dark = "Dark" in (entry.get("appearance") or "")
            found.setdefault(dark, {})[scale] = catalog.directory / entry["file"]
    return found.get(variant == "dark") or found.get(False, {})


def make_app_pictures(root, catalogs, variant, images_dir):
    """Writes images/apps/APP/: APP_PICTURES, at the densities Apple drew.
    A picture the installer lacks is left out."""
    for app, pictures in APP_PICTURES.items():
        target = images_dir / "apps" / app
        target.mkdir(parents=True, exist_ok=True)
        for name, source in pictures.items():
            if isinstance(source, tuple):
                catalog = catalogs.get(source[0])
                found = catalog_pictures(catalog, source[1], variant) if catalog else {}
                for scale, suffix in ((1, ""), (2, "@2x")):
                    if scale in found:
                        shutil.copyfile(found[scale], target / f"{name}{suffix}.png")
                if not found:
                    print(f"warning: no picture {source[1]} in {source[0]} for {app}'s {name}", file=sys.stderr)
                continue
            path = root / source
            if not path.is_file():
                print(f"warning: {path} is missing; {app} draws its {name}", file=sys.stderr)
            elif path.suffix == ".pdf":
                make_theme.convert_status_picture(path, target / f"{name}.png", 1)
                make_theme.convert_status_picture(path, target / f"{name}@2x.png", 2)
            else:
                with Image.open(path) as picture:
                    make_theme.save_densities([picture.convert("RGBA")], target, name, picture.width // 2)


def ensure_catalogs(work, root):
    """Loads decoded CoreUI catalogs from work/artwork/, decoding on demand if needed."""
    artwork = work / "artwork"
    targets = {
        "system": (f"{SYSTEM_APPEARANCE_RESOURCES}/SystemAppearance.car", artwork / "system-appearance"),
        "dark_aqua": (f"{SYSTEM_APPEARANCE_RESOURCES}/DarkAquaAppearance.car", artwork / "dark-aqua-appearance"),
        "dark": (f"{SYSTEM_APPEARANCE_RESOURCES}/DarkAppearance.car", artwork / "dark-appearance"),
        "vibrant_light": (f"{SYSTEM_APPEARANCE_RESOURCES}/VibrantLightAppearance.car", artwork / "vibrant-light"),
        "assets": (f"{SYSTEM_APPEARANCE_RESOURCES}/Assets.car", artwork / "assets"),
        "corewlankit": ("System/Library/PrivateFrameworks/CoreWLANKit.framework/Versions/A/Resources/Assets.car",
                        artwork / "corewlankit"),
        "notification-center": ("System/Library/CoreServices/NotificationCenter.app/Contents/Resources/Assets.car",
                                artwork / "notification-center"),
        # The programs whose pictures the App Store's apps draw with (APP_PICTURES).
        **{catalog: (f"Applications/{program}.app/Contents/Resources/Assets.car", artwork / catalog)
           for catalog, program in APP_CATALOGS.items()},
    }
    catalogs = {}
    for key, (rel_car, out_dir) in targets.items():
        if not (out_dir / "index.json").is_file():
            src_car = root / rel_car
            if src_car.is_file():
                carfile.decode(src_car, out_dir)
        if (out_dir / "index.json").is_file():
            catalogs[key] = CarCatalog(out_dir)

    if "system" not in catalogs and "dark_aqua" not in catalogs and "dark" not in catalogs:
        fail("No Mojave CoreUI artwork (SystemAppearance / DarkAquaAppearance) found in work/artwork or installer root/.")
    return catalogs


def primary_catalog(catalogs, is_dark):
    if is_dark:
        return catalogs.get("dark_aqua") or catalogs.get("dark") or catalogs.get("system") or next(iter(catalogs.values()))
    return catalogs.get("system") or catalogs.get("dark_aqua") or catalogs.get("dark") or next(iter(catalogs.values()))


def build_palette(variant, catalogs):
    """Builds variant colour tokens seeded by CoreUI colors.json where present."""
    palette = dict(VARIANT_DEFAULTS[variant])
    primary = primary_catalog(catalogs, palette["dark"])

    color_map = {
        "accent": ["controlAccentColor", "systemBlueColor", "controlAccentBlueColor"],
        "window_bg": ["windowBackgroundColor"],
        "text": ["labelColor", "controlTextColor"],
        "secondary_text": ["secondaryLabelColor"],
        "disabled_text": ["disabledControlTextColor"],
        "base_bg": ["textBackgroundColor", "controlBackgroundColor"],
        "border": ["separatorColor", "gridColor"],
    }
    for key, candidates in color_map.items():
        found = primary.color(candidates)
        if not found:
            continue
        if key == "accent" and parse_hex_rgba(found)[3] < 240:
            # Skip translucent focus rings so selection/accent stay crisp Mojave blue.
            continue
        palette[key] = found
    palette["window_bg"] = opaque_hex(palette["window_bg"], VARIANT_DEFAULTS[variant]["window_bg"])
    palette["base_bg"] = opaque_hex(palette["base_bg"], VARIANT_DEFAULTS[variant]["base_bg"])
    palette["accent"] = opaque_hex(palette["accent"], palette["window_bg"])
    palette["control_text"] = opaque_hex(palette["text"], palette["window_bg"])
    palette["overview_line"] = opaque_hex(palette["border"], palette["window_bg"])
    return palette


def extract_traffic_lights(catalogs, palette, images_dir):
    """Writes close/minimize/maximize window button sets; returns (w, h)."""
    primary = primary_catalog(catalogs, palette["dark"])
    size = 12
    # Mojave WindowFrame_WindowControlButtons_Regular.psd encodes dim1:
    # 0 = Close (Red), 1 = Minimize (Yellow), 2 = Zoom/Maximize (Green).
    specs = {
        "close": (0, "btn_close", "#9f1d1b", [r"WindowFrame_WindowControlButtons_Regular", r"titlebar.*close"]),
        "minimize": (1, "btn_minimize", "#985712", [r"WindowFrame_WindowControlButtons_Regular", r"titlebar.*mini"]),
        "maximize": (2, "btn_maximize", "#0b6516", [r"WindowFrame_WindowControlButtons_Regular", r"titlebar.*(zoom|full)"]),
    }

    for btn_name, (dim1, fill_key, rim_hex, patterns) in specs.items():
        fill_hex = palette[fill_key]
        pair_normal = primary.best_pair(patterns, state=0, presentation=0, dim1=dim1, max_size=24)
        if pair_normal is None:
            pair_normal = primary.best_pair(patterns, state=0, presentation=0, max_size=24)
        if pair_normal:
            size = max(12, pair_normal[0].width)
        else:
            pair_normal = make_circle_pair(size, fill_hex, rim_hex)

        # The green button uses diagonal fullscreen arrows on hover/press
        # rather than the '+' zoom glyph from WindowControlButtons dim1=2.
        pair_hover = (
            make_circle_pair(size, fill_hex, rim_hex, "maximize", "#0000009e")
            if btn_name == "maximize"
            else (
                primary.best_pair(patterns, state=1, presentation=0, dim1=dim1, max_size=24)
                or make_circle_pair(size, fill_hex, rim_hex, btn_name, "#0000009e")
            )
        )
        pair_pressed = (
            make_circle_pair(size, fill_hex, rim_hex, "maximize", "#000000d8")
            if btn_name == "maximize"
            else (
                primary.best_pair(patterns, state=2, presentation=0, dim1=dim1, max_size=24)
                or make_circle_pair(size, fill_hex, rim_hex, btn_name, "#000000d8")
            )
        )
        pair_inactive = (
            primary.best_pair(patterns, state=0, presentation=1, dim1=dim1, max_size=24)
            or make_circle_pair(size, palette["btn_inactive"], palette["btn_inactive_rim"])
        )
        pair_disabled = (
            primary.best_pair(patterns, state=4, presentation=0, dim1=dim1, max_size=24)
            or pair_inactive
        )

        for state_name, pair in [
            ("normal", pair_normal),
            ("hover", pair_hover),
            ("pressed", pair_pressed),
            ("inactive", pair_inactive),
            ("disabled", pair_disabled),
        ]:
            save_pair(pair[0], pair[1], images_dir / f"{btn_name}-{state_name}")

    return size, size


def extract_panel_assets(root, catalogs, palette, images_dir):
    """Writes Mojave translucent panel background, title highlight, and Apple menu logo."""
    bg1 = Image.new("RGBA", (1, 24), parse_hex_rgba(palette["panel_fill"]))
    bg2 = Image.new("RGBA", (1, 48), parse_hex_rgba(palette["panel_fill"]))
    save_pair(bg1, bg2, images_dir / "panel-background")

    hi1 = Image.new("RGBA", (1, 24), parse_hex_rgba(palette["accent"]))
    hi2 = Image.new("RGBA", (1, 48), parse_hex_rgba(palette["accent"]))
    save_pair(hi1, hi2, images_dir / "panel-title-highlight")

    # Search Apple menu logo across Assets.car and appearance .car catalogs
    logo_pair = None
    for key in ("assets", "vibrant_light", "system", "dark_aqua", "dark"):
        cat = catalogs.get(key)
        if cat:
            logo_pair = cat.best_pair([r"^Apple(@2x)?\.png", r"Apple Black", r"apple.?logo", r"menubar.*apple"], max_size=36)
            if logo_pair:
                break

    if logo_pair is None:
        logo_pair = find_icon_asset(
            root,
            [
                "System/Library/CoreServices/Menu Extras/Apple.menu/Contents/Resources/Apple.pdf",
                "System/Library/PrivateFrameworks/LoginUIKit.framework/Versions/A/Frameworks/"
                "LoginUICore.framework/Versions/A/Resources/apple_logo.png",
                f"{SYSTEM_APPEARANCE_RESOURCES}/AppleLogo.png",
            ],
            16,
        )

    if logo_pair is None:
        canvas = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
        d = ImageDraw.Draw(canvas)
        d.ellipse((14, 18, 50, 56), fill=(0, 0, 0, 255))
        d.polygon([(31, 16), (39, 6), (41, 12), (33, 19)], fill=(0, 0, 0, 255))
        logo_pair = (
            canvas.resize((16, 16), Image.LANCZOS),
            canvas.resize((32, 32), Image.LANCZOS),
        )

    save_pair(tint_mask(logo_pair[0], palette["panel_text"]),
              tint_mask(logo_pair[1], palette["panel_text"]),
              images_dir / "panel-logo")
    save_pair(tint_mask(logo_pair[0], palette["accent_text"]),
              tint_mask(logo_pair[1], palette["accent_text"]),
              images_dir / "panel-logo-highlighted")


def render_pdf(pdf_path, density, target_height=None):
    """Renders a PDF file at `density` (72 * density dpi) and optionally scales by height."""
    if not pdf_path.is_file() or not shutil.which("pdftocairo"):
        return None
    with tempfile.TemporaryDirectory() as scratch:
        out_base = Path(scratch) / "render"
        res = subprocess.run(
            ["pdftocairo", "-png", "-transp", "-singlefile", "-r", str(72 * density),
             str(pdf_path), str(out_base)],
            capture_output=True, text=True,
        )
        png = out_base.with_suffix(".png")
        if res.returncode != 0 or not png.is_file():
            return None
        img = Image.open(png).convert("RGBA")
    if target_height is not None and img.height != target_height:
        w = max(1, round(img.width * target_height / img.height))
        img = img.resize((w, target_height), Image.LANCZOS)
    return img


def tiff_frame(path, width):
    """Returns the frame matching `width` (or closest) from a multi-page TIFF."""
    if not path.is_file():
        return None
    with Image.open(path) as pictures:
        fallback = None
        for frame in range(getattr(pictures, "n_frames", 1)):
            pictures.seek(frame)
            if pictures.width == width:
                return pictures.convert("RGBA")
            if fallback is None or pictures.width > fallback.width:
                fallback = pictures.convert("RGBA")
    if fallback is not None and fallback.width != width:
        return fallback.resize((width, width), Image.LANCZOS)
    return fallback


def extract_status_and_dialog_icons(root, catalogs, palette, images_dir):
    """Extracts dialog icons, menu bar status glyphs, and Volume HUD pictures."""
    dialog_dir = images_dir / "dialog"
    dialog_dir.mkdir(parents=True, exist_ok=True)
    panel_dir = images_dir / "panel"
    panel_dir.mkdir(parents=True, exist_ok=True)

    # Power / session dialog icons (64px / 128px @2x), falling back to CoreTypes alerts.
    login_dir = root / "System/Library/CoreServices/loginwindow.app/Contents/Resources"
    login_dialogs = {
        "system-shutdown": "ShutDown.tiff",
        "system-reboot": "Restart.tiff",
        "system-log-out": "LogOut.tiff",
        "system-suspend": "Sleep.tiff",
    }
    dialog_icons = {}
    for name, file_name in login_dialogs.items():
        im1 = tiff_frame(login_dir / file_name, 64)
        im2 = tiff_frame(login_dir / file_name, 128)
        if im1 is not None and im2 is not None:
            save_pair(im1, im2, dialog_dir / name)
            dialog_icons[name] = f"images/dialog/{name}.png"
    if not dialog_icons:
        for name, candidates in {
            "dialog-information": [f"{CORETYPES_RESOURCES}/AlertNoteIcon.icns"],
            "dialog-warning": [f"{CORETYPES_RESOURCES}/AlertCautionIcon.icns"],
            "dialog-error": [f"{CORETYPES_RESOURCES}/AlertStopIcon.icns"],
            "dialog-question": [f"{CORETYPES_RESOURCES}/GenericQuestionMarkIcon.icns"],
        }.items():
            pair = find_icon_asset(root, candidates, 64)
            if pair is not None:
                save_pair(pair[0], pair[1], dialog_dir / name)
                dialog_icons[name] = f"images/dialog/{name}.png"

    # Optional fingerprint prompt icon from TouchID.prefPane (user's generated theme only).
    fp_pair = find_icon_asset(
        root,
        ["System/Library/PreferencePanes/TouchID.prefPane/Contents/Resources/touchid_icon.icns"],
        64,
    )
    if fp_pair is not None:
        save_pair(fp_pair[0], fp_pair[1], dialog_dir / "fingerprint")
        dialog_icons["fingerprint"] = "images/dialog/fingerprint.png"

    # Panel status icons at native menu-extra point sizes (1x and @2x).
    battery_dir = root / "System/Library/PrivateFrameworks/BatteryUIKit.framework/Versions/A/Resources"
    pdf_status_sources = {
        "audio-volume-muted": root / f"{MENU_EXTRAS_DIR}/Volume.menu/Contents/Resources/Volume1.pdf",
        "audio-volume-low": root / f"{MENU_EXTRAS_DIR}/Volume.menu/Contents/Resources/Volume2.pdf",
        "audio-volume-medium": root / f"{MENU_EXTRAS_DIR}/Volume.menu/Contents/Resources/Volume3.pdf",
        "audio-volume-high": root / f"{MENU_EXTRAS_DIR}/Volume.menu/Contents/Resources/Volume4.pdf",
        "bluetooth-active": root / f"{MENU_EXTRAS_DIR}/Bluetooth.menu/Contents/Resources/Bluetooth_Idle.pdf",
        "bluetooth-disabled": root / f"{MENU_EXTRAS_DIR}/Bluetooth.menu/Contents/Resources/Bluetooth_Off.pdf",
        "media-eject": root / f"{MENU_EXTRAS_DIR}/Eject.menu/Contents/Resources/Eject.pdf",
        "preferences-system-notifications": root / "System/Library/CoreServices/SystemUIServer.app/Contents/Resources/menuitemNormal.pdf",
        "battery-good-charging": battery_dir / "BatteryCharging.pdf",
        "battery-full-charged": battery_dir / "BatteryChargedAndPlugged.pdf",
        "battery-missing": battery_dir / "BatteryNone.pdf",
    }
    status_icons = {}
    for icon_name, src_pdf in pdf_status_sources.items():
        p1 = render_pdf(src_pdf, 1)
        p2 = render_pdf(src_pdf, 2)
        if p1 is not None and p2 is not None:
            save_pair(tint_mask(p1, palette["panel_text"]), tint_mask(p2, palette["panel_text"]), panel_dir / icon_name)
            status_icons[icon_name] = f"images/panel/{icon_name}.png"

    search_pdf = root / "System/Library/PrivateFrameworks/ConsoleKit.framework/Versions/A/Resources/search-glyph.pdf"
    s1 = render_pdf(search_pdf, 1, target_height=13)
    s2 = render_pdf(search_pdf, 2, target_height=26)
    if s1 is not None and s2 is not None:
        save_pair(tint_mask(s1, palette["panel_text"]), tint_mask(s2, palette["panel_text"]), panel_dir / "edit-find")
        status_icons["edit-find"] = "images/panel/edit-find.png"

    # Battery levels 0..100 composited from BatteryEmpty.pdf (23x12) + BatteryLevelCapB-{L,M,R}.pdf (2x8).
    outline_path = battery_dir / "BatteryEmpty.pdf"
    cap_paths = {k: battery_dir / f"BatteryLevelCapB-{k}.pdf" for k in ("L", "M", "R")}
    if outline_path.is_file() and all(p.is_file() for p in cap_paths.values()):
        outlines = {d: render_pdf(outline_path, d) for d in (1, 2)}
        caps = {(k, d): render_pdf(p, d) for k, p in cap_paths.items() for d in (1, 2)}
        if all(outlines.values()) and all(caps.values()):
            left, top, bar_width_1x = 2, 2, 16
            for level in range(0, 101, 10):
                bar_w = round(bar_width_1x * level / 100)
                imgs = {}
                for d in (1, 2):
                    pic = outlines[d].copy()
                    cap_w = caps[("L", d)].width
                    bar_px = bar_w * d
                    for col in range(0, bar_px, cap_w):
                        piece = "L" if col == 0 else ("R" if col + cap_w >= bar_px else "M")
                        pic.alpha_composite(caps[(piece, d)], (left * d + col, top * d))
                    imgs[d] = tint_mask(pic, palette["panel_text"])
                icon_name = f"battery-level-{level}"
                save_pair(imgs[1], imgs[2], panel_dir / icon_name)
                status_icons[icon_name] = f"images/panel/{icon_name}.png"

    # Wi-Fi signal bars from CoreWLANKit Assets.car.
    wlan_cat = catalogs.get("corewlankit")
    if wlan_cat is not None:
        for icon_name, pat in {
            "network-wireless-signal-none": r"\bAirPort0(?:-1)?\.png(?:\s|$)",
            "network-wireless-signal-weak": r"\bAirPort1(?:-1)?\.png(?:\s|$)",
            "network-wireless-signal-ok": r"\bAirPort2(?:-1)?\.png(?:\s|$)",
            "network-wireless-signal-good": r"\bAirPort3(?:-1)?\.png(?:\s|$)",
            "network-wireless-signal-excellent": r"\bAirPort4(?:-1)?\.png(?:\s|$)",
            "network-wireless-offline": r"\bAirPortOff(?:-1)?\.png(?:\s|$)",
        }.items():
            pair = wlan_cat.best_pair([pat], max_size=32)
            if pair is not None:
                save_pair(tint_mask(pair[0], palette["panel_text"]),
                          tint_mask(pair[1], palette["panel_text"]),
                          panel_dir / icon_name)
                status_icons[icon_name] = f"images/panel/{icon_name}.png"

    # On-screen volume display pictures (OSDUIHelper Volume.pdf & Mute.pdf centered in 200x200 box).
    has_volume_pictures = False
    osd_dir = root / "System/Library/CoreServices/OSDUIHelper.app/Contents/Resources"
    v_vol = {d: render_pdf(osd_dir / "Volume.pdf", d) for d in (1, 2)}
    v_mute = {d: render_pdf(osd_dir / "Mute.pdf", d) for d in (1, 2)}
    if all(v_vol.values()) and all(v_mute.values()):
        for name, rendered in (("volume", v_vol), ("muted", v_mute)):
            canvases = {}
            for d in (1, 2):
                canvas = Image.new("RGBA", (200 * d, 200 * d), (0, 0, 0, 0))
                tinted = tint_mask(rendered[d], palette["text"])
                x = (200 * d - tinted.width) // 2
                y = 10 * d
                canvas.alpha_composite(tinted, (x, y))
                canvases[d] = canvas
            save_pair(canvases[1], canvases[2], images_dir / f"volume-display-{name}")
        has_volume_pictures = True

    return status_icons, dialog_icons, has_volume_pictures


def extract_dock_assets(root, catalogs, palette, images_dir, variant="light"):
    """Writes Dock trash, poof strip, and Mojave grid box assets."""
    dock_dir = root / DOCK_RESOURCES
    if variant == "dark":
        empty_candidates = [
            f"{DOCK_RESOURCES}/trashempty2.png",
            f"{DOCK_RESOURCES}/trashempty.png",
            f"{CORETYPES_RESOURCES}/TrashIcon.icns",
        ]
        full_candidates = [
            f"{DOCK_RESOURCES}/trashfull2.png",
            f"{DOCK_RESOURCES}/trashfull.png",
            f"{CORETYPES_RESOURCES}/FullTrashIcon.icns",
        ]
    else:
        empty_candidates = [f"{DOCK_RESOURCES}/trashempty.png", f"{CORETYPES_RESOURCES}/TrashIcon.icns"]
        full_candidates = [f"{DOCK_RESOURCES}/trashfull.png", f"{CORETYPES_RESOURCES}/FullTrashIcon.icns"]
    empty_pair = find_icon_asset(root, empty_candidates, 128)
    full_pair = find_icon_asset(root, full_candidates, 128)
    if empty_pair:
        save_pair(empty_pair[0], empty_pair[1], images_dir / "dock-trash-empty")
    if full_pair:
        save_pair(full_pair[0], full_pair[1], images_dir / "dock-trash-full")

    # Poof animation strip (5 square frames horizontally or vertically in Apple's poof.png)
    poof_path = dock_dir / "poof.png"
    poof_pair = None
    if poof_path.is_file():
        img = Image.open(poof_path).convert("RGBA")
        poof2 = dock_dir / "poof@2x.png"
        img2 = Image.open(poof2).convert("RGBA") if poof2.is_file() else img.resize((img.width * 2, img.height * 2), Image.LANCZOS)
        poof_pair = (img, img2)
    elif "dock" in catalogs:
        poof_pair = catalogs["dock"].best_pair([r"poof"])
    if poof_pair is None:
        poof_pair = poof_from_frames(root)
    if poof_pair is None:
        strip1 = Image.new("RGBA", (64, 320), (255, 255, 255, 0))
        d = ImageDraw.Draw(strip1)
        for i, rad in enumerate((26, 22, 18, 12, 6)):
            cy = i * 64 + 32
            d.ellipse((32 - rad, cy - rad, 32 + rad, cy + rad), fill=(240, 240, 240, max(30, 210 - i * 40)))
        strip2 = strip1.resize((128, 640), Image.LANCZOS)
        poof_pair = (strip1, strip2)
    save_pair(stacked_frames(poof_pair[0]), stacked_frames(poof_pair[1]), images_dir / "dock-poof")

    # Open stack indicator (down arrow tile shown in the Dock while a stack is open).
    arrow_pair = None
    if (dock_dir / "pileArrow.png").is_file():
        img1 = Image.open(dock_dir / "pileArrow.png").convert("RGBA")
        p2 = dock_dir / "pileArrow@2x.png"
        img2 = Image.open(p2).convert("RGBA") if p2.is_file() else img1.resize((img1.width * 2, img1.height * 2), Image.LANCZOS)
        arrow_pair = (img1, img2)
    elif "dock" in catalogs:
        arrow_pair = catalogs["dock"].best_pair([r"pileArrow"])
    if arrow_pair is None:
        arrow_pair = make_stack_open_arrow_pair(variant)
    save_pair(arrow_pair[0], arrow_pair[1], images_dir / "dock-folder-tile-open")


def make_stack_open_arrow_pair(variant="light"):
    """Draws a crisp open-stack down-arrow tile at 128 and 256 px."""
    imgs = []
    stroke = (255, 255, 255, 190) if variant == "dark" else (0, 0, 0, 110)
    fill_bg = (40, 40, 44, 150) if variant == "dark" else (255, 255, 255, 190)
    tri_fill = (255, 255, 255, 210) if variant == "dark" else (96, 96, 102, 200)
    for size in (128, 256):
        # Render at 2x then downsample for clean antialiased edges.
        scale = 2
        s = size * scale
        canvas = Image.new("RGBA", (s, s), (0, 0, 0, 0))
        d = ImageDraw.Draw(canvas)
        pad = round(s * 0.06)
        radius = round(s * 0.14)
        border = max(2, round(s * 0.02))
        d.rounded_rectangle((pad, pad, s - pad, s - pad), radius=radius,
                            fill=fill_bg, outline=stroke, width=border)
        cx = s / 2
        top = round(s * 0.43)
        bot = round(s * 0.65)
        half_w = round(s * 0.21)
        d.polygon([(cx - half_w, top), (cx + half_w, top), (cx, bot)], fill=tri_fill)
        imgs.append(canvas.resize((size, size), Image.LANCZOS))
    return (imgs[0], imgs[1])


def poof_from_frames(root):
    """Apple's poof cloud from its five separate frames, one below the other,
    at 64 and 128 pixels a frame; None if a frame is missing."""
    paths = [root / POOF_FRAMES.format(index) for index in range(1, 6)]
    if not all(path.is_file() for path in paths):
        return None
    frames = [Image.open(path).convert("RGBA").resize((128, 128), Image.LANCZOS) for path in paths]
    strip2 = Image.new("RGBA", (128, 128 * len(frames)), (0, 0, 0, 0))
    for index, frame in enumerate(frames):
        strip2.paste(frame, (0, index * 128))
    return (strip2.resize((64, 64 * len(frames)), Image.LANCZOS), strip2)


def stacked_frames(strip):
    """The Dock plays a strip's square frames from top to bottom
    (docs/themes/dock.md); a strip laid out side by side is restacked."""
    if strip.width <= strip.height:
        return strip
    size = strip.height
    stacked = Image.new("RGBA", (size, size * (strip.width // size)), (0, 0, 0, 0))
    for index in range(strip.width // size):
        stacked.paste(strip.crop((index * size, 0, (index + 1) * size, size)), (0, index * size))
    return stacked


def extract_notification_center_assets(catalogs, images_dir):
    """Extracts Mojave Notification Center DND moon and ON/OFF switch sprites."""
    cat = catalogs.get("notification-center")
    if cat is None:
        return
    target = images_dir / "notifications"
    target.mkdir(parents=True, exist_ok=True)
    mapping = {
        "dnd-moon": "DNDMoon",
        "switch-on": "switch_on",
        "switch-off": "switch_off",
        "switch-knob": "switch_knob",
        "switch-knob-pressed": "switch_knob_pressed",
    }
    for out_name, car_name in mapping.items():
        found = catalog_pictures(cat, car_name, "light")
        for scale, suffix in ((1, ""), (2, "@2x")):
            src = found.get(scale)
            if src is not None and src.is_file():
                shutil.copyfile(src, target / f"{out_name}{suffix}.png")


def extract_controls(catalogs, palette, images_dir):
    """Extracts 9-slice Mojave controls from CoreUI catalogs with clean state images."""
    controls_dir = images_dir / "controls"
    controls_dir.mkdir(parents=True, exist_ok=True)
    primary = primary_catalog(catalogs, palette["dark"])

    def make_bezel(width, height, radius, fill_hex, border_hex):
        c2 = Image.new("RGBA", (width * 2, height * 2), (0, 0, 0, 0))
        d2 = ImageDraw.Draw(c2)
        d2.rounded_rectangle(
            (0, 0, width * 2 - 1, height * 2 - 1),
            radius=radius * 2,
            fill=parse_hex_rgba(fill_hex),
            outline=parse_hex_rgba(border_hex),
            width=2,
        )
        return c2.resize((width, height), Image.LANCZOS), c2

    def write_control(out_name, patterns, state=0, value=0, fallback_size=(28, 22),
                      radius=4, fill_hex=None, border_hex=None):
        pair = primary.best_pair(patterns, state=state, value=value, presentation=0, max_size=80)
        if pair is None and value != 0:
            pair = primary.best_pair(patterns, state=state, presentation=0, max_size=80)
        if pair is None:
            w, h = fallback_size
            pair = make_bezel(w, h, radius, fill_hex or palette["button_bg"], border_hex or palette["button_border"])
        save_pair(pair[0], pair[1], controls_dir / out_name)

    btn_patterns = [r"^PushButton_Regular", r"pushbutton.*regular", r"pushbutton"]
    write_control("button", btn_patterns, state=0, fill_hex=palette["button_bg"])
    write_control("button-pressed", btn_patterns, state=2, fill_hex=palette["button_pressed"])
    write_control("button-default", btn_patterns, state=0, value=1, fill_hex=palette["accent"], border_hex=palette["accent"])
    write_control("button-default-pressed", btn_patterns, state=2, value=1, fill_hex=palette["accent"], border_hex=palette["accent"])
    write_control("button-box", btn_patterns, state=0, fill_hex=palette["button_bg"])
    write_control("button-pressed-box", btn_patterns, state=2, fill_hex=palette["button_pressed"])
    write_control("button-disabled-box", btn_patterns, state=4, fill_hex=palette["control_fill"])
    write_control("button-default-box", btn_patterns, state=0, value=1, fill_hex=palette["accent"], border_hex=palette["accent"])
    write_control("button-default-pressed-box", btn_patterns, state=2, value=1, fill_hex=palette["accent"], border_hex=palette["accent"])
    small_btn = [r"^PushButton_Small", r"^PushButton_Regular"]
    write_control("button-small", small_btn, state=0, fallback_size=(26, 20), fill_hex=palette["button_bg"])
    write_control("button-small-pressed", small_btn, state=2, fallback_size=(26, 20), fill_hex=palette["button_pressed"])
    write_control("button-small-disabled", small_btn, state=4, fallback_size=(26, 20), fill_hex=palette["control_fill"])

    # Indicators (checkbox & radio)
    cb_pat = [r"^CheckBox_CheckBox_Regular", r"checkbox"]
    write_control("checkbox-off", cb_pat, state=0, value=0, fallback_size=(18, 18), radius=3, fill_hex=palette["base_bg"])
    write_control("checkbox-off-pressed", cb_pat, state=2, value=0, fallback_size=(18, 18), radius=3, fill_hex=palette["button_pressed"])
    write_control("checkbox-off-disabled", cb_pat, state=4, value=0, fallback_size=(18, 18), radius=3, fill_hex=palette["control_fill"])
    write_control("checkbox-on", cb_pat, state=0, value=1, fallback_size=(18, 18), radius=3, fill_hex=palette["accent"], border_hex=palette["accent"])
    write_control("checkbox-on-pressed", cb_pat, state=2, value=1, fallback_size=(18, 18), radius=3, fill_hex=palette["accent"], border_hex=palette["accent"])
    write_control("checkbox-on-disabled", cb_pat, state=4, value=1, fallback_size=(18, 18), radius=3, fill_hex=palette["control_fill"])
    write_control("checkbox-mixed", cb_pat, state=0, value=2, fallback_size=(18, 18), radius=3, fill_hex=palette["accent"], border_hex=palette["accent"])

    rd_pat = [r"^RadioButton_RadioButton_Regular", r"radiobutton", r"\bradio\b"]
    write_control("radio-off", rd_pat, state=0, value=0, fallback_size=(18, 18), radius=9, fill_hex=palette["base_bg"])
    write_control("radio-off-pressed", rd_pat, state=2, value=0, fallback_size=(18, 18), radius=9, fill_hex=palette["button_pressed"])
    write_control("radio-off-disabled", rd_pat, state=4, value=0, fallback_size=(18, 18), radius=9, fill_hex=palette["control_fill"])
    write_control("radio-on", rd_pat, state=0, value=1, fallback_size=(18, 18), radius=9, fill_hex=palette["accent"], border_hex=palette["accent"])
    write_control("radio-on-pressed", rd_pat, state=2, value=1, fallback_size=(18, 18), radius=9, fill_hex=palette["accent"], border_hex=palette["accent"])
    write_control("radio-on-disabled", rd_pat, state=4, value=1, fallback_size=(18, 18), radius=9, fill_hex=palette["control_fill"])

    # Text fields, progress bars, tabs, popups, sliders
    tf_pat = [r"^TextField_Regular", r"textfield", r"text_field"]
    write_control("text-field", tf_pat, state=0, fallback_size=(24, 22), radius=0, fill_hex=palette["base_bg"])
    write_control("text-field-disabled", tf_pat, state=4, fallback_size=(24, 22), radius=0, fill_hex=palette["control_fill"])

    write_control("progress-track", [r"^ProgressIndicatorBar_Track_Regular", r"progress.*track"], fallback_size=(16, 6), radius=3, fill_hex=palette["control_fill"], border_hex=palette["border"])
    write_control("progress-fill", [r"^ProgressIndicatorBar_Fill_Regular", r"progress.*fill"], fallback_size=(16, 6), radius=3, fill_hex=palette["accent"], border_hex=palette["accent"])

    seg_pat = [r"^TabView_TabViewButton_Regular", r"^SegmentedControl_Regular", r"tabbutton"]
    write_control("tab", seg_pat, state=0, value=0, fallback_size=(24, 22), radius=4, fill_hex=palette["button_bg"])
    write_control("tab-pressed", seg_pat, state=2, value=0, fallback_size=(24, 22), radius=4, fill_hex=palette["button_pressed"])
    write_control("tab-selected", seg_pat, state=0, value=1, fallback_size=(24, 22), radius=4, fill_hex=palette["tab_selected"], border_hex=palette["accent"])
    write_control("tab-selected-pressed", seg_pat, state=2, value=1, fallback_size=(24, 22), radius=4, fill_hex=palette["accent"], border_hex=palette["accent"])
    write_control("tab-disabled", seg_pat, state=4, value=0, fallback_size=(24, 22), radius=4, fill_hex=palette["control_fill"])
    write_control("tab-pane", [r"^TabView_TabViewPane", r"groupbox"], fallback_size=(24, 24), radius=5, fill_hex=palette["window_bg"])

    pop_pat = [r"^PopUpButton_PopUpButton_Regular", r"popupbutton"]
    write_control("popup", pop_pat, state=0, fallback_size=(34, 22), radius=4, fill_hex=palette["button_bg"])
    write_control("popup-pressed", pop_pat, state=2, fallback_size=(34, 22), radius=4, fill_hex=palette["button_pressed"])
    write_control("popup-disabled", pop_pat, state=4, fallback_size=(34, 22), radius=4, fill_hex=palette["control_fill"])

    tool_pat = [r"\bToolbarButton(?:@2x)?\.psd(?:\s|$)", r"\bTexturedButton(?:@2x)?\.psd(?:\s|$)"]
    write_control("tool-button", tool_pat, state=0, fallback_size=(26, 22), radius=4, fill_hex=palette["button_bg"])
    write_control("tool-button-pressed", tool_pat, state=2, fallback_size=(26, 22), radius=4, fill_hex=palette["button_pressed"])
    write_control("tool-button-disabled", tool_pat, state=4, fallback_size=(26, 22), radius=4, fill_hex=palette["control_fill"])

    write_control("slider-track", [r"^Slider_SliderTrack_Regular_Horizontal", r"slider.*track"], fallback_size=(16, 4), radius=2, fill_hex=palette["control_fill"], border_hex=palette["border"])
    knob_pat = [r"^Slider_SliderKnob_Regular_Horizontal", r"slider.*knob"]
    write_control("slider-thumb", knob_pat, state=0, fallback_size=(16, 16), radius=8, fill_hex=palette["button_bg"])
    write_control("slider-thumb-pressed", knob_pat, state=2, fallback_size=(16, 16), radius=8, fill_hex=palette["button_pressed"])
    write_control("slider-thumb-disabled", knob_pat, state=4, fallback_size=(16, 16), radius=8, fill_hex=palette["control_fill"])

    trim_control_group(
        controls_dir, "button",
        ["button", "button-pressed", "button-default", "button-default-pressed",
         "button-box", "button-pressed-box", "button-disabled-box",
         "button-default-box", "button-default-pressed-box"],
    )
    trim_control_group(controls_dir, "button-small", ["button-small", "button-small-pressed", "button-small-disabled"])
    trim_control_group(controls_dir, "popup", ["popup", "popup-pressed", "popup-disabled"])


def trim_control_group(controls_dir, normal_name, all_names):
    """Trims transparent bezel padding from a group of @2x controls and rebuilds 1x."""
    ref_2x = controls_dir / f"{normal_name}@2x.png"
    if not ref_2x.is_file():
        return
    with Image.open(ref_2x) as ref_im:
        bbox = ref_im.convert("RGBA").getchannel("A").getbbox()
        w, h = ref_im.size
    if not bbox:
        return
    x0, y0, x1, y1 = bbox
    box = (x0 & ~1, y0 & ~1, min(w, (x1 + 1) & ~1), min(h, (y1 + 1) & ~1))
    cw, ch = box[2] - box[0], box[3] - box[1]
    if box == (0, 0, w, h) or cw < 16 or ch < 16:
        return
    for name in all_names:
        p2 = controls_dir / f"{name}@2x.png"
        p1 = controls_dir / f"{name}.png"
        if not p2.is_file():
            continue
        with Image.open(p2) as im2:
            if im2.size != (w, h):
                continue
            cropped = im2.convert("RGBA").crop(box)
        cropped.save(p2)
        cropped.resize((cw // 2, ch // 2), Image.LANCZOS).save(p1)


def extract_wallpapers(root, output_dir):
    """Extracts Mojave Light & Dark wallpapers from Desktop Pictures (or Mojave.heic)."""
    source_dir = root / DESKTOP_PICTURES_DIR
    dest_dir = output_dir / "wallpapers"
    dest_dir.mkdir(parents=True, exist_ok=True)
    if not source_dir.is_dir():
        return "Mojave Day.jpg", "Mojave Night.jpg"

    day_file = "Mojave Day.jpg"
    night_file = "Mojave Night.jpg"
    for pic in sorted(source_dir.iterdir()):
        if not pic.is_file():
            continue
        if pic.suffix.lower() in (".jpg", ".jpeg", ".png"):
            target_name = pic.stem + ".jpg"
            target = dest_dir / target_name
            if not target.exists():
                if pic.suffix.lower() in (".jpg", ".jpeg"):
                    shutil.copyfile(pic, target)
                else:
                    Image.open(pic).convert("RGB").save(target, quality=92)

    def mean_luminance(image_path):
        with Image.open(image_path) as im:
            small = im.convert("RGB").resize((64, 36), Image.BILINEAR)
            pixels = list(small.getdata())
            return sum(0.2126 * r + 0.7152 * g + 0.0722 * b for r, g, b in pixels) / len(pixels)

    if not ((dest_dir / day_file).is_file() and (dest_dir / night_file).is_file()):
        heic_candidates = sorted(source_dir.glob("Mojave*.heic"))
        if heic_candidates and (shutil.which("heif-convert") or shutil.which("magick")):
            heic = heic_candidates[0]
            with tempfile.TemporaryDirectory() as scratch:
                frames = []
                if shutil.which("heif-convert"):
                    res = subprocess.run(
                        ["heif-convert", str(heic), str(Path(scratch) / "frame.png")],
                        capture_output=True, text=True,
                    )
                    if res.returncode == 0:
                        frames = sorted(Path(scratch).glob("frame*.png"))
                elif shutil.which("magick"):
                    res = subprocess.run(
                        ["magick", str(heic), str(Path(scratch) / "frame-%02d.png")],
                        capture_output=True, text=True,
                    )
                    if res.returncode == 0:
                        frames = sorted(Path(scratch).glob("frame-*.png"))
                if frames:
                    ranked = sorted((mean_luminance(f), f) for f in frames)
                    Image.open(ranked[-1][1]).convert("RGB").save(dest_dir / day_file, quality=92)
                    Image.open(ranked[0][1]).convert("RGB").save(dest_dir / night_file, quality=92)

    available = sorted(p.name for p in dest_dir.glob("*.jpg"))
    if available:
        if not (dest_dir / day_file).is_file():
            day_file = available[0]
        if not (dest_dir / night_file).is_file():
            night_file = available[-1]
    return day_file, night_file


def detect_font_families(fonts_dir):
    """Returns (text_family, display_family) from an extracted fonts folder."""
    text_family = "Helvetica Neue"
    if (fonts_dir / "SFNSText.ttf").is_file():
        text_family = ".SF NS Text"
    elif fonts_dir.is_dir():
        for probe in sorted(fonts_dir.glob("SFNS*.ttf")) + sorted(fonts_dir.glob("*.ttf")) + sorted(fonts_dir.glob("*.otf")):
            try:
                name = ImageFont.truetype(str(probe), 13).getname()[0]
                if name:
                    text_family = name
                    break
            except Exception:
                continue
    display_family = ".SF NS Display" if (fonts_dir / "SFNSDisplay.ttf").is_file() else text_family
    return text_family, display_family


def extract_fonts(root, output_dir):
    """Copies SF Pro / system fonts and returns (text_family, display_family)."""
    source_dir = root / FONTS_DIR
    dest_dir = output_dir / "fonts"
    dest_dir.mkdir(parents=True, exist_ok=True)
    if not source_dir.is_dir():
        return "Helvetica Neue", "Helvetica Neue"

    preferred = []
    for pattern in ("SFNSDisplay*.otf", "SFNSDisplay*.ttf", "SFNSText*.otf", "SFNSText*.ttf", "SFNS*.ttf"):
        preferred.extend(sorted(source_dir.glob(pattern)))
    if not preferred:
        for pattern in ("*.ttf", "*.otf"):
            preferred.extend(sorted(source_dir.glob(pattern)))

    for font_path in preferred:
        shutil.copyfile(font_path, dest_dir / font_path.name)

    return detect_font_families(dest_dir)


def build_theme_text(variant, palette, font_family, button_size, status_icons, dialog_icons, wallpaper_name,
                     has_volume_pictures=False, display_font_family=None):
    """Formats the complete schema-valid theme.toml for Mojave Light or Dark."""
    display_family = display_font_family or font_family
    bw, bh = button_size
    panel_text = palette["panel_text"]
    accent = palette["accent"]

    def status_lines(icons):
        return "\n".join(f'"{k}" = "{v}"' for k, v in sorted(icons.items()))

    close_lines = "\n".join(
        f'{s:8} = {{ image = "images/close-{s}.png" }}'
        for s in ("normal", "hover", "pressed", "inactive", "disabled")
    )
    min_lines = "\n".join(
        f'{s:8} = {{ image = "images/minimize-{s}.png" }}'
        for s in ("normal", "hover", "pressed", "inactive", "disabled")
    )
    max_lines = "\n".join(
        f'{s:8} = {{ image = "images/maximize-{s}.png" }}'
        for s in ("normal", "hover", "pressed", "inactive", "disabled")
    )

    is_dark = palette["dark"]
    dark_kvantum_line = "dark = true\n" if is_dark else ""
    icon_theme = palette["icon_theme"]
    volume_pictures_block = (
        '\n[volume_display.pictures]\n'
        'volume = "images/volume-display-volume.png"\n'
        'muted = "images/volume-display-muted.png"\n'
        if has_volume_pictures else ""
    )

    overhang = max(0, (bw - 12) // 2)
    spacing = max(2, 8 - 2 * overhang)
    edge_inset = max(4, 8 - overhang)

    return f"""# {palette["theme_name"]} theme, built from macOS 10.14 Mojave assets.
[theme]
name = "{palette["theme_name"]}"
description = "{palette["description"]}"
format = 0

[fonts]
exclude_font_dirs = ["sea-lion", "lucida-grande"]
interface    = {{ family = "{font_family}", size = 13 }}
window_title = {{ family = "{font_family}", size = 13 }}
panel        = {{ family = "{font_family}", size = 14 }}
dock_label   = {{ family = "{font_family}", size = 13 }}
notification_list = {{ family = "{font_family}", size = 13 }}
notification_list_heading = {{ family = "{font_family}", size = 14, bold = true }}
notification_list_time = {{ family = "{font_family}", size = 11, bold = true }}
lock_name    = {{ family = "{display_family}", size = 20 }}
dock_folder  = {{ family = "{font_family}", size = 12, bold = true }}
window_overview_label = {{ family = "{font_family}", size = 13, bold = true }}
menu         = {{ family = "{font_family}", size = 14 }}
search         = {{ family = "{font_family}", size = 13 }}
search_heading = {{ family = "{font_family}", size = 11 }}
search_label   = {{ family = "{font_family}", size = 12, bold = true }}
dialog_title = {{ family = "{font_family}", size = 13, bold = true }}
dialog_text  = {{ family = "{font_family}", size = 11 }}
theme_installer_heading = {{ family = "{font_family}", size = 15, bold = true }}
theme_installer_text    = {{ family = "{font_family}", size = 13 }}
about_version = {{ family = "{font_family}", size = 12 }}
about_label   = {{ family = "{font_family}", size = 11, bold = true }}
about_value   = {{ family = "{font_family}", size = 11 }}
about_button  = {{ family = "{font_family}", size = 11 }}
about_footer  = {{ family = "{font_family}", size = 10 }}
app_store_tab     = {{ family = "{font_family}", size = 11 }}
app_store_heading = {{ family = "{font_family}", size = 14 }}
app_store_title   = {{ family = "{display_family}", size = 22 }}
app_store_name    = {{ family = "{font_family}", size = 12 }}
app_store_text    = {{ family = "{font_family}", size = 12 }}
app_store_small   = {{ family = "{font_family}", size = 10 }}
app_store_button  = {{ family = "{font_family}", size = 9, bold = true }}
program_switcher = {{ family = "{font_family}", size = 12, bold = true }}
desktop_icon = {{ family = "{font_family}", size = 12, bold = false }}
banner_title = {{ family = "{font_family}", size = 13, bold = true }}
banner_text  = {{ family = "{font_family}", size = 11 }}
app_grid_label = {{ family = "{font_family}", size = 13, bold = true }}

[window.titlebar]
height = 22
background          = {{ gradient = ["{palette["titlebar_top"]}", "{palette["titlebar_bottom"]}"], positions = [0, 1] }}
background_inactive = {{ gradient = ["{palette["titlebar_inactive_top"]}", "{palette["titlebar_inactive_bottom"]}"], positions = [0, 1] }}
separator          = ["{palette["titlebar_separator"]}"]
separator_inactive = ["{palette["titlebar_separator_inactive"]}"]
highlight          = ["{palette["titlebar_highlight"]}"]
highlight_inactive = ["{palette["titlebar_highlight_inactive"]}"]
background_joined = {{ gradient = ["{palette["titlebar_top"]}", "{palette["titlebar_bottom"]}"], positions = [0, 1] }}
separator_joined = ["#00000000"]
background_joined_inactive = {{ gradient = ["{palette["toolbar_top"]}", "{palette["toolbar_top"]}"], positions = [0, 1] }}
separator_joined_inactive = ["#00000000"]
title_color          = "{palette["title_color"]}"
title_color_inactive = "{palette["title_color_inactive"]}"
title_align = "center"
title_padding = 8

[window.buttons]
size = [{bw}, {bh}]
spacing = {spacing}
edge_inset = {edge_inset}
hover_together = true

[window.buttons.close]
{close_lines}

[window.buttons.minimize]
{min_lines}

[window.buttons.maximize]
{max_lines}

[window.frame]
border_width = 0
border_color = "#000000"
border_color_inactive = "#000000"
resize_grip = 4
resize_grip_in_title_bar = 3
resize_corner = 15
corner_radius = 6
bottom_corner_radius = 5
rim          = ["{palette["window_rim_top"]}", "{palette["window_rim_sides"]}", "{palette["window_rim_bottom"]}"]
rim_inactive = ["{palette["window_rim_inactive_top"]}", "{palette["window_rim_inactive_sides"]}", "{palette["window_rim_inactive_bottom"]}"]
{palette["window_inner_rim_lines"]}

[window.snap_preview]
color = "#0a60ff33"
border_color = "{accent}"
border_width = 2

[window.shadow]
color = "#000000a8"
blur_radius = 54
offset = [0, 24]
color_inactive = "#00000068"
blur_radius_inactive = 14
offset_inactive = [0, 6]

[panel]
height = 24
background = {{ image = "images/panel-background.png" }}
separator = ["{palette["panel_separator"]}"]
highlight = ["{palette["panel_highlight"]}"]
logo = "images/panel-logo.png"
text_color = "{panel_text}"
leave_full_screen_button = false
edge_padding = 18
logo_spacing = 18
item_spacing = 20
app_name_bold = true
shadow = {{ color = "#00000060", blur = 12 }}
title_highlight = {{ image = "images/panel-title-highlight.png" }}
title_highlight_text_color = "{palette["accent_text"]}"
logo_highlighted = "images/panel-logo-highlighted.png"
logo_highlight_overhang = 7

[panel.status]
spacing = 16
text_gap = 4
icon_size = 14
icon_scale = 0.92

[panel.status.gaps]
"preferences-system-notifications" = 11

[panel.status.icons]
{status_lines(status_icons)}

[dialog]
width = 420
title_bar = true
background = "{palette["window_bg"]}"
text_color = "{palette["text"]}"
icon_size = 64
icon_inset = [14, 14]
text_left = 94
text_width = 308
title_top = 20
title_line_height = 17
text_gap = 6
text_line_height = 14
button_gap_above = 16
button_inset = [20, 18]
button_padding = 18
button_min_width = 78
button_height = 22
button = {{ image = "images/controls/button.png", slice = [5, 5, 5, 5] }}
button_pressed = {{ image = "images/controls/button-pressed.png", slice = [5, 5, 5, 5] }}
button_default = {{ image = "images/controls/button-default.png", slice = [5, 5, 5, 5] }}
button_default_pressed = {{ image = "images/controls/button-default-pressed.png", slice = [5, 5, 5, 5] }}
button_default_text_color = "{palette["accent_text"]}"
button_text_baseline_row = 15
top_share = 0.22

[dialog.icons]
{status_lines(dialog_icons)}

[about]
layout = "tabs"
width = 586
height = 354
background = "{palette["window_bg"]}"
toolbar_bg = "{palette["toolbar_top"]}"
separator_color = "{palette["border"]}"
tab_bg = "{palette["button_bg"]}"
tab_active_bg = "{palette["button_pressed"]}"
tab_border = "{palette["button_border"]}"
tab_text_color = "{palette["secondary_text"]}"
tab_active_text_color = "{palette["text"]}"
circle_border = "#ffffff"
card_bg = "{palette["base_bg"]}"
accent_color = "{palette["accent"]}"
text_color = "{palette["text"]}"
version_color = "{palette["secondary_text"]}"
footer_color = "{palette["secondary_text"]}"
picture_top = 26
version_top = 136
update_button_top = 158
rows_top = 198
row_pitch = 26
row_height = 14
row_gap = 9
side_margin = 20
more_button_gap = 8
footer_gap = 10
footer_pitch = 13
bottom_gap = 14
button_height = 24
button_width = 128
button_padding = 16
button_text_baseline_row = 16
button = {{ image = "images/controls/button-small.png", slice = [5, 5, 5, 5] }}
button_pressed = {{ image = "images/controls/button-small-pressed.png", slice = [5, 5, 5, 5] }}
button_disabled = {{ image = "images/controls/button-small-disabled.png", slice = [5, 5, 5, 5] }}
button_disabled_text_color = "{palette["disabled_text"]}"

[app_store]
layout = "sidebar"
width = 1040
height = 680
background = "{palette["window_bg"]}"
sidebar_bg = "{"#26262ab8" if is_dark else "#ececefb8"}"
sidebar_border = "{palette["border"]}"
sidebar_selection = "{"#ffffff1e" if is_dark else "#00000016"}"
card_bg = "{"#2a2a2e" if is_dark else "#f6f6f8"}"
card_border = "{palette["border"]}"
accent_color = "{accent}"
text_color = "{palette["text"]}"
heading_color = "{palette["secondary_text"]}"
secondary_text_color = "{palette["secondary_text"]}"
failure_text_color = "#c03030"
separator_color = "{palette["border"]}"
side_margin = 24
toolbar = {{ gradient = ["{palette["toolbar_top"]}", "{palette["toolbar_bottom"]}"] }}
toolbar_inactive = {{ gradient = ["{palette["toolbar_inactive_top"]}", "{palette["toolbar_inactive_bottom"]}"] }}
toolbar_border_color = "{palette["toolbar_line"]}"
toolbar_border_color_inactive = "{palette["toolbar_line_inactive"]}"
toolbar_margin = 8
toolbar_height = 33
toolbar_controls_top = 2
tab_height = 22
tab_padding = 10
tab_selected_text_color = "{palette["text"]}"
tab_selected = {{ color = "{"#ffffff1e" if is_dark else "#00000018"}", radius = 4 }}
back_forward_size = [53, 23]
back_forward = {{ color = "{palette["button_bg"]}", radius = 4, border = {{ color = "{palette["button_border"]}", width = 1 }} }}
back_forward_pressed = {{ color = "{palette["button_pressed"]}", radius = 4, border = {{ color = "{palette["button_border"]}", width = 1 }} }}
back_forward_inactive = {{ color = "{palette["control_fill"]}", radius = 4, border = {{ color = "{palette["border"]}", width = 1 }} }}
back_forward_separator = {{ color = "{palette["button_border"]}" }}
back_forward_separator_width = 1
back_forward_separator_inset = [2, 2]
arrow_color = "{palette["text"]}"
search_field_size = [180, 26]
search_field = {{ color = "{palette["control_fill"]}", radius = 6, border = {{ color = "{palette["button_border"]}", width = 1 }} }}
search_text_color = "{palette["text"]}"
tab_text_color = "{palette["text"]}"
badge = {{ color = "{accent}", radius = 9 }}
badge_text_color = "#ffffff"
heading_height = 30
tile_width = 245
tile_height = 108
tile_icon_size = 64
page_icon_size = 128
information_width = 190
screenshot_height = 340
row_height = 68
row_icon_size = 44
button_height = 24
small_button_height = 22
button_padding = 12
button = {{ color = "{palette["button_bg"]}", radius = 4, border = {{ color = "{palette["button_border"]}", width = 1 }} }}
button_pressed = {{ color = "{palette["button_pressed"]}", radius = 4 }}
button_text_color = "{palette["text"]}"
button_confirm = {{ color = "{accent}", radius = 4 }}
button_confirm_pressed = {{ color = "{accent}", radius = 4 }}
button_confirm_text_color = "{palette["accent_text"]}"
progress_track = {{ color = "{palette["control_fill"]}", radius = 3 }}
progress_bar = {{ color = "{accent}", radius = 3 }}

[theme_installer]
width = 640
height = 500
news_width = 668
news_icon_size = 64
news_item_gap = 4
background = {{ color = "{palette["installer_bg"]}" }}
sidebar_width = 180
sidebar = {{ color = "{palette["installer_sidebar"]}" }}
sidebar_line_color = "{palette["border"]}"
steps_top = 36
step_pitch = 30
step_inset = 22
step_marker_size = 10
step_marker_gap = 10
step_text_color = "{palette["secondary_text"]}"
step_current_text_color = "{palette["text"]}"
step_marker_waiting = {{ color = "#00000000", radius = 5, border = {{ color = "{palette["secondary_text"]}", width = 1 }} }}
step_marker_current = {{ color = "{accent}", radius = 5 }}
step_marker_done = {{ color = "{palette["secondary_text"]}", radius = 5 }}
content_margin = 22
heading_height = 40
text_color = "{palette["text"]}"
secondary_text_color = "{palette["secondary_text"]}"
pane = {{ color = "{palette["installer_pane"]}", radius = 5, border = {{ color = "{palette["border"]}", width = 1 }} }}
pane_padding = 18
paragraph_gap = 12
summary_mark_size = 44
note = {{ color = "{palette["control_fill"]}", radius = 5, border = {{ color = "{palette["border"]}", width = 1 }} }}
drop_well = {{ color = "{palette["window_bg"]}", radius = 10, border = {{ color = "{palette["border"]}", width = 2 }} }}
drop_well_ready = {{ color = "{palette["installer_pane"]}", radius = 10, border = {{ color = "{accent}", width = 2 }} }}
drop_well_height = 220
drop_well_icon_size = 64
drop_well_picture = "share/icons/{palette["icon_theme"]}/128x128/devices/media-optical.png"
progress_height = 8
progress_track = {{ color = "{palette["control_fill"]}", radius = 4 }}
progress_fill = {{ color = "{accent}", radius = 4 }}
stage_pitch = 24
stage_waiting_color = "{palette["secondary_text"]}"
stage_running_color = "{accent}"
stage_done_color = "#28c940"
stage_failed_color = "#ff5f57"
button_bar_height = 56
disabled_button_opacity = 0.45

[settings.overview]
columns = 8
icon_size = 40
cell_pitch = 82
first_cell_middle = 47
line_pitch = 92
group_bottom = 19
icon_top = 22
label_baseline = 79
label_line_pitch = 14
label_font_size = 12
label_color = "{palette["control_text"]}"
stripe = "{palette["window_bg"]}"
stripe_alternate = "{palette["installer_sidebar"]}"
line_colors = ["{palette["overview_line"]}", "{palette["overview_line"]}"]
light_line_colors = ["{palette["window_bg"]}", "{palette["installer_pane"]}"]
unified_toolbar = true
joined_nav = false
show_all_icon = true
capsule_search = false

[animation.settings_page]
kind = "resize"
duration_ms = 200

[program_switcher]
background = {{ color = "{palette["dock_bg"]}", radius = 20, border = {{ color = "{palette["dock_border"]}", width = 1 }} }}
icon_size = 128
icon_gap = 4
padding = [28, 24, 30, 24]
mark = {{ color = "#00000040", radius = 12, border = {{ color = "#ffffff", width = 3 }} }}
mark_reach = 4
name = {{ color = "#ffffff", height = 18, padding = 12, gap = 8, background = {{ color = "#00000078", radius = 9 }} }}
appear_after_ms = 190

[search]
width = 680
placement = "centered"
top_share = 0.27
headings = "above"
heading_row_height = 24
right_inset = 46
header_height = 56
header_background = {{ color = "#00000000" }}
header_line_color = "{palette["border"]}"
header_text_color = "{palette["text"]}"
label_gap = 6
heading_width = 124
heading_gap = 8
heading_color = "{palette["secondary_text"]}"
heading_column_color = "{palette["base_bg"]}"
divider_color = "{palette["menu_sep"]}"
field_inset = 8
field_right = 8
field_top = 8
field_height = 40
field_font_size = 20
field_icon_size = 22
field_icon_inset = 12
field_text_baseline_row = 27
field = {{ color = "#00000000", radius = 0 }}
field_text_inset = 42
field_text_color = "{palette["text"]}"
row_height = 24
highlight = {{ color = "{accent}" }}
highlight_text_color = "{palette["accent_text"]}"
row_gap = 0
kind_gap = 8
results_padding = 6
icon_size = 20
icon_inset = 14
name_inset = 44

[search.clear_button]
size = 14
right_inset = 6
color = "{palette["secondary_text"]}"
cross_color = "{palette["accent_text"]}"
cross_length = 8
cross_thickness = 2

[search.box]
background = "{palette["menu_bg"]}"
corner_radius = 12
shadow = {{ color = "#00000066", offset = [0, 14], blur = 28 }}

[screenshot_flash]
color = "#ffffff"
opacity = 0.6

[animation.screenshot_flash]
duration_ms = 250
curve = "ease-out"

[notifications.list]
width = 320
background = {{ color = "{palette["notif_list_bg"]}" }}
edge_shadow = ["#00000020", "#00000014", "#0000000a"]
text_color = "{palette["notif_list_text"]}"
heading_color = "{palette["notif_list_heading"]}"
heading_height = 24
section_height = 26
section_background = {{ color = "{palette["notif_list_section"]}" }}
icon_left = 10
text_left = 32
close_right = 8
unread_left = 11
unread_top = 10
title_top = 4
line_height = 17
time_right = 12
entry_bottom_padding = 8
divider_color = "{palette["menu_sep"]}"
empty_text_top = 280

# On macOS 10.14 Mojave, Notification Center slides on top of the desktop.
[animation.notification_list]
kind = "slide"
duration_ms = 265
curve = "ease-in-out"

[notifications.banner]
width = 340
top_gap = 12
edge_gap = 14
backgrounds = [
    {{ color = "{palette["notif_banner_bg"]}", radius = 10, border = {{ color = "{palette["notif_banner_border"]}", width = 1 }} }},
    {{ color = "{palette["notif_banner_bg"]}", radius = 10, border = {{ color = "{palette["notif_banner_border"]}", width = 1 }} }},
    {{ color = "{palette["notif_banner_bg"]}", radius = 10, border = {{ color = "{palette["notif_banner_border"]}", width = 1 }} }}
]
heights = [52, 58, 70]
background_margins = [0, 0, 0, 0]
icon_size = 34
icon_inset = [12, 10]
text_left = 56
text_right = 14
title_baseline_row = 23
text_baseline_row = 39
text_line_height = 15
title_color = "{palette["notif_banner_text"]}"
text_color = "{palette["notif_banner_sub"]}"
gap = 8

[app_grid]
background_blur = 20
background_veil = "#00000028"
columns = 7
rows = 5
column_pitch = 184
row_pitch = 158
first_row_top = 77
columns_shift = -3
icon_size = 96
label_baseline = 114
label_color = "#ffffff"
label_shadow_color = "#000000a0"

[app_grid.search]
top = 25
width = 250
height = 27
background = {{ color = "#ffffff28", radius = 6, border = {{ color = "#ffffff40", width = 1 }} }}
icon_inset = [8, 5]
text_left = 28
text_color = "#ffffff"

[app_grid.page_dots]
size = 8
pitch = 15
center_above_bottom = 111
color = "#ffffff"
other_color = "#ffffff38"

[window_overview]
drawn_by = "shell"
backdrop = {{ gradient = ["#3d3f44", "#2b2d31"] }}
stage_scale = 1.0
stage_top_share = 0.0
stage_blur = 14
stage_veil = "{palette["overview_veil"]}"
windows_top_share = 0.19
windows_bottom_share = 0.85
windows_side_margin = 36
most_window_scale = 0.85
group_gap = 50
group_icon_size = 48
group_icon_rise = 5
group_icon_shadow = {{ color = "#00000060", blur = 10 }}
group_name_gap = 0
label_color = "#ffffff"
label_shadow_color = "#000000b0"
selection = {{ color = "#00000000", radius = 6, border = {{ color = "#2e8bf7eb", width = 4 }} }}
selection_reach = 4
close_button = false
hover_label = {{ background = {{ color = "#dcdce0d6", radius = 5, border = {{ color = "#00000026", width = 1 }} }}, text_color = "#1d1d1f", padding = 10, height = 24 }}

[window_overview.strip]
collapse_on_idle = true
collapsed_height = 34
top = 22
picture_scale = 0.1
mark_width = 2
mark_color = "#ffffffc8"
name_gap = 14
slide = 30
picture_gap = 80
close_delay_ms = 800
background = {{ color = "{palette["overview_strip_bg"]}" }}
separator = "{palette["overview_strip_sep"]}"
bottom_padding = 38

[menu]
background = "{palette["menu_bg"]}"
corner_radius = 6
padding = 5
item_height = 20
text_baseline_row = 14
text_inset = 20
text_color = "{palette["text"]}"
disabled_text_color = "{palette["disabled_text"]}"
separator_height = 10
separator_line_row = 5
separator_color = "{palette["menu_sep"]}"
highlight = {{ color = "{accent}" }}
highlight_text_color = "{palette["accent_text"]}"
shortcut_end_inset = 12
shortcut_gap = 20
shadow = {{ color = "#0000004d", offset = [0, 10], blur = 16 }}
rim = "{palette["menu_rim"]}"
submenu_arrow = "\\u25b6"
submenu_arrow_shape = {{ width = 7, height = 9, color = "{palette["menu_arrow"]}", end_inset = 12, middle_above_baseline = 5 }}
check_mark = "\\u2713"
check_mark_shape = {{ width = 10, height = 11, left_inset = 6, stroke = 2, color = "{palette["menu_arrow"]}", start = [0.5, 5.0], bend = [4.5, 9.5], end = [9.2, 0.3], middle_above_baseline = 4 }}

[menu.key_symbols]
Control = "\\u2303"
Shift = "\\u21e7"
Alt = "\\u2325"
Super = "\\u2318"
Left = "\\u2190"
Up = "\\u2191"
Right = "\\u2192"
Down = "\\u2193"
Backspace = "\\u232b"
Escape = "\\u238b"

[animation.menu_close]
kind = "fade"
duration_ms = 120
blink_ms = 60

[dock]
icon_size = 64
compact_icon_size = 52
compact_up_to_height = 800
tile_margin = 1
headroom = 1
base = [0.0, 6]
end_padding = [0.0, 4]
row_shift = 0
end_trim = 0
fit_spare_tiles = 2
fit_overhang = 10
largest_icon_size = 128
smallest_icon_size = 16
magnification_reach = 3
magnification_ramp_ms = [1, 42]
pressed_darken = 0.4
tile_slide_ms = 190
tile_appear_ms = 180
tile_appear_scale = 0.1

[dock.shelf]
shape = "box"
flat_bottom = true
height_above_base = [1.0, 2]
background = {{ color = "{palette["dock_bg"]}", radius = 5 }}

[dock.indicator]
fill = {{ color = "{palette["dock_indicator"]}", radius = 2 }}
width = 4
height = 4
center_height = 3

[dock.separator]
width = 0.45
bottom = 7
top_gap = 7
color = "{palette["dock_separator"]}"
line_width = 1

[dock.icon_shadow]
color = "#00000040"
blur = 7
raise = 1

[dock.trash]
empty_image = "images/dock-trash-empty.png"
full_image = "images/dock-trash-full.png"

[dock.remove_effect]
image = "images/dock-poof.png"
frames = 5
size = 64
frame_ms = 50

[dock.label]
background = "{palette["dock_bg"]}"
text_color = "{palette["text"]}"
height = 22
corner_radius = 5
padding = 10
pointer_width = 12
pointer_height = 6
gap = 6
fade_out_ms = 140

[dock.badge]
background = {{ color = "#ff3b30" }}
border_share = 0

[dock.launch_bounce]
half_period_ms = 345
height = [0.22, 0.0]
longest_ms = 10000

[dock.menu]
background = "{palette["menu_bg"]}"
text_color = "{palette["text"]}"
disabled_text_color = "{palette["disabled_text"]}"
separator_color = "{palette["menu_sep"]}"
rim = "{palette["menu_rim"]}"
pointer = {{ width = 25, height = 13 }}
tile_gap = 6
icon_size = 16
icon_gap = 4
icon_item_height = 21
scroll_arrow_height = 19
scroll_speed = 100
top_margin = 5

[dock.folder]
open_image = "images/dock-folder-tile-open.png"

[dock.folder.grid]
side_padding = 16
cell_width = 128
cell_height = 128
first_row_top = 40
bottom_padding = 10
icon_size = 100
label_baseline = 111
label_width = 116
label_color = "{palette["dock_grid_label"]}"
label_shadow_color = "#00000000"
title_baseline = 19
title_color = "{palette["dock_grid_title"]}"
screen_margin = 32
stage_share = 0.8
fit_spacing = 28
selection = {{ color = "{palette["dock_grid_selection"]}", radius = 6 }}
scroll_fade = 10
scroll_snap_ms = 230
scroll_snap_curve = "linear"
scroll_bar_width = 6
scroll_bar_color = "{palette["dock_grid_title"]}"
scroll_bar_fade_ms = 300
label_expanded = {{ fill = {{ color = "{palette["menu_bg"]}", radius = 9 }}, text_color = "{palette["text"]}", height = 18, padding = 9 }}

[dock.folder.fan]
icon_size = 64
pitch = 64
turn_per_entry = 1.5
most_entries = 16
label_gap = 5
label_lift = 2
label_width = 240
open_image_size = 56

[dock.minimized]
shows = "picture"
badge_share = 0.39

[volume_display]
width = 200
height = 200
bottom = 140
background = {{ color = "{palette["dock_bg"]}", radius = 18 }}
icon_size = 64
{volume_pictures_block}
[volume_display.segments]
count = 16
width = 9
height = 6
pitch = 10
left = 20
top = 168
color = "{palette["volume_seg_fill"]}"
empty_color = "#00000000"
track_color = "{palette["volume_seg_track"]}"
track_padding = 1
track_radius = 2

[animation.volume_display]
stay_ms = 1100
fade_out_ms = 600

[lock]
text_color = "#ffffff"
text_shadow_color = "#00000080"
backdrop_veil = {{ color = "#00000000" }}
name_baseline = 146

[lock.box]
width = 280
height = 220
center_y = 0.46
fill = {{ color = "#00000000" }}

[lock.picture]
size = 96
top = 20
round = true

[lock.field]
top = 166
width = 190
height = 24
fill = {{ color = "#ffffff38", radius = 5, border = {{ width = 1, color = "#ffffff4d" }} }}
focus_rings = []
text_inset = 10
placeholder_color = "#ffffffa6"

[lock.clock]
right = 24
baseline = 18
color = "#ffffffd8"

[animation.lock_wrong]
kind = "shake"
swings = [-14, 14, -14, 8, -8, 6]
swing_ms = 67

[sounds]
pack = "{SOUND_THEME_NAME}"

[icons]
theme = "{icon_theme}"

[cursors]
theme = "{icon_theme}"
size = 24

[controls]
kvantum_base = "{palette["kvantum_base"]}"
{dark_kvantum_line}window_color = "{palette["window_bg"]}"
text_color = "{palette["control_text"]}"
base_color = "{palette["base_bg"]}"
highlight_color = "{accent}"
highlight_text_color = "{palette["accent_text"]}"

[controls.tool_bar]
fill = ["{palette["toolbar_top"]}", "{palette["toolbar_bottom"]}"]
bottom_line = "{palette["toolbar_line"]}"
fill_inactive = ["{palette["toolbar_inactive_top"]}", "{palette["toolbar_inactive_bottom"]}"]
bottom_line_inactive = "{palette["toolbar_line_inactive"]}"

[controls.selected_item]
fill = ["{accent}", "{accent}"]
top_line = "{accent}"
bottom_line = "{accent}"
text_color = "{palette["accent_text"]}"

[controls.button]
slice = [5, 5, 5, 5]
normal = "images/controls/button-box.png"
pressed = "images/controls/button-pressed-box.png"
disabled = "images/controls/button-disabled-box.png"
default = "images/controls/button-default-box.png"
default_pressed = "images/controls/button-default-pressed-box.png"

[controls.checkbox]
size = [16, 16]
off = {{ normal = "images/controls/checkbox-off.png", pressed = "images/controls/checkbox-off-pressed.png", disabled = "images/controls/checkbox-off-disabled.png" }}
on = {{ normal = "images/controls/checkbox-on.png", pressed = "images/controls/checkbox-on-pressed.png", disabled = "images/controls/checkbox-on-disabled.png" }}
mixed = {{ normal = "images/controls/checkbox-mixed.png" }}

[controls.radio]
size = [16, 16]
off = {{ normal = "images/controls/radio-off.png", pressed = "images/controls/radio-off-pressed.png", disabled = "images/controls/radio-off-disabled.png" }}
on = {{ normal = "images/controls/radio-on.png", pressed = "images/controls/radio-on-pressed.png", disabled = "images/controls/radio-on-disabled.png" }}

[controls.text_field]
slice = [3, 3, 3, 3]
normal = "images/controls/text-field.png"
disabled = "images/controls/text-field-disabled.png"

[controls.progress_bar]
track = "images/controls/progress-track.png"
track_slice = [0, 3, 0, 3]
fill = "images/controls/progress-fill.png"
shows_percentage = false

[controls.tabs]
slice = [4, 6, 4, 6]
normal = "images/controls/tab.png"
pressed = "images/controls/tab-pressed.png"
selected = "images/controls/tab-selected.png"
selected_pressed = "images/controls/tab-selected-pressed.png"
disabled = "images/controls/tab-disabled.png"
selected_text_color = "{palette["text"]}"
joined = true
centered = true
on_pane_edge = true
pane = "images/controls/tab-pane.png"
pane_slice = [3, 3, 3, 3]

[controls.popup_button]
slice = [5, 18, 5, 6]
normal = "images/controls/popup.png"
pressed = "images/controls/popup-pressed.png"
disabled = "images/controls/popup-disabled.png"
includes_arrows = true
text_inset = 10

[controls.tool_button]
slice = [5, 5, 5, 5]
normal = "images/controls/tool-button.png"
pressed = "images/controls/tool-button-pressed.png"
disabled = "images/controls/tool-button-disabled.png"

[controls.slider]
track = "images/controls/slider-track.png"
track_slice = [1, 3, 1, 3]
thumb = "images/controls/slider-thumb.png"
thumb_pressed = "images/controls/slider-thumb-pressed.png"
thumb_disabled = "images/controls/slider-thumb-disabled.png"

[animation.minimize]
kind = "genie"
duration_ms = 450

[animation.window_open]
kind = "pop"
duration_ms = 200
curve = "ease-out"

[animation.window_resize]
kind = "none"
duration_ms = 260
curve = "ease-in-out"

[desktops]
gap = 64
gap_color = "#000000"

[animation.desktop_switch]
duration_ms = 480
curve = [0.3, 0.525, 0.25, 1.0]

[animation.dock_hide]
duration_ms = 220
curve = "ease-in-out"
show_delay_ms = 140
hide_delay_ms = 280

[animation.window_overview]
duration_ms = 240
curve = "ease-in-out"

[animation.app_grid]
kind = "zoom"
duration_ms = 160
close_duration_ms = 220

[animation.dock_folder]
kind = "grow"
duration_ms = 380
close_duration_ms = 260

[animation.dock_folder_fan]
kind = "rise"
duration_ms = 210
close_duration_ms = 150

[animation.app_grid_page]
kind = "slide"
duration_ms = 420
curve = "ease-out"

[animation.banner]
arrive = {{ kind = "slide", duration_ms = 350, curve = "ease-out" }}
leave = {{ kind = "slide", fade = true, duration_ms = 480, curve = "ease-in" }}

[desktop]
background = {{ image = "wallpapers/{wallpaper_name}", fit = "cover" }}
pictures = "wallpapers"

[desktop.icons]
icon_size = 64
row_pitch = 112
column_pitch = 112
top = 8
edge_to_icon_middle = 62
bottom_room = 110
picked = {{ color = "#0000004f", radius = 5, border = {{ color = "#ffffff3b", width = 2 }} }}
picked_reach = 4
name = {{ color = "#ffffff", shadow_color = "#000000a0", height = 18, padding = 6, gap = 5, most_width = 110, picked_background = {{ color = "{accent}", radius = 4 }} }}
preview_frame = {{ color = "#ffffff", width = 3, share = 0.86, shadow_color = "#00000080", shadow_blur = 4, shadow_drop = 1 }}
band = {{ color = "#ffffff26", border_color = "#ffffff91", border_width = 1 }}
"""


def link_dark_shared_assets(light_dir, output_dir):
    """Links fonts, wallpapers, icons, cursors and sounds from Mojave Light into Mojave Dark."""
    if not light_dir or not light_dir.is_dir():
        return
    for shared in ("fonts", "wallpapers"):
        src = light_dir / shared
        dst = output_dir / shared
        if src.exists() and not dst.exists():
            dst.symlink_to(Path("..") / light_dir.name / shared)

    light_icons = light_dir / "share" / "icons" / LIGHT_ICON_THEME
    if light_icons.is_dir():
        share = output_dir / "share"
        dark_icons = share / "icons" / DARK_ICON_THEME
        dark_icons.mkdir(parents=True, exist_ok=True)
        for child in sorted(light_icons.iterdir()):
            if child.is_dir():
                dst_dir = dark_icons / child.name
                if child.name in ("22x22", "22x22@2"):
                    # Sidebar icons (Dolphin Places) are black shapes; tint light grey for dark mode.
                    for src_png in child.rglob("*.png"):
                        rel = src_png.relative_to(child)
                        target_png = dst_dir / rel
                        target_png.parent.mkdir(parents=True, exist_ok=True)
                        with Image.open(src_png) as im:
                            tint_mask(im, "#c8c8cc").save(target_png)
                elif not dst_dir.exists():
                    dst_dir.symlink_to(Path("../../../..") / light_dir.name / "share" / "icons" / LIGHT_ICON_THEME / child.name)
        idx = light_icons / "index.theme"
        if idx.is_file():
            text = idx.read_text()
            text = re.sub(r"^Name=.*$", f"Name={DARK_ICON_THEME}", text, count=1, flags=re.M)
            text = re.sub(r"^Inherits=.*$", f"Inherits={make_dark_theme.ICON_PARENTS}", text, count=1, flags=re.M)
            (dark_icons / "index.theme").write_text(text)

    light_sounds = light_dir / "share" / "sounds"
    if light_sounds.is_dir():
        sounds_link = output_dir / "share" / "sounds"
        sounds_link.parent.mkdir(parents=True, exist_ok=True)
        if not sounds_link.exists():
            sounds_link.symlink_to(Path("..") / ".." / light_dir.name / "share" / "sounds")


def copy_user_pictures(root: Path, output: Path):
    """Copies User Pictures categories if present in the installer."""
    src = root / "Library/User Pictures"
    if not src.is_dir():
        return
    dest = output / "user-pictures"
    for pic in sorted(src.rglob("*")):
        if not pic.is_file() or pic.suffix.lower() not in (".png", ".jpg", ".jpeg", ".tif", ".tiff"):
            continue
        rel = pic.relative_to(src)
        out_path = (dest / rel).with_suffix(".png" if pic.suffix.lower() in (".tif", ".tiff") else pic.suffix.lower())
        out_path.parent.mkdir(parents=True, exist_ok=True)
        if pic.suffix.lower() in (".tif", ".tiff"):
            Image.open(pic).convert("RGBA").save(out_path, "PNG")
        else:
            shutil.copyfile(pic, out_path)


def extract_login_assets(root: Path, output: Path, images_dir: Path, wallpaper_name: str):
    """Copies LoginUIKit sleep/restart/shutdown icons and links login-wallpaper."""
    luik = root / "System/Library/PrivateFrameworks/LoginUIKit.framework"
    if luik.is_dir():
        all_pngs = sorted(luik.rglob("*.png"))
        for keys, dest in (
            (("sleep",), "login-sleep.png"),
            (("restart",), "login-restart.png"),
            (("shutdown", "shut_down", "power"), "login-shutdown.png"),
        ):
            cands = [p for p in all_pngs if any(k in p.name.lower() for k in keys)]
            hi = [p for p in cands if "@2x" in p.name.lower()]
            pick = hi[0] if hi else (cands[0] if cands else None)
            if pick:
                shutil.copyfile(pick, images_dir / dest)
    wp = output / "wallpapers" / wallpaper_name
    if wp.is_file():
        shutil.copyfile(wp, images_dir / ("login-wallpaper" + wp.suffix))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("work", type=Path, help="work folder with root/ and artwork/")
    parser.add_argument("output", type=Path, help="output theme folder")
    parser.add_argument("--variant", choices=("light", "dark"), default="light")
    parser.add_argument("--light-theme", type=Path, default=None,
                        help="built Mojave Light folder (used by --variant dark to link shared assets)")
    arguments = parser.parse_args()

    work = arguments.work
    root = work / "root"
    output = arguments.output
    variant = arguments.variant

    catalogs = ensure_catalogs(work, root)
    palette = build_palette(variant, catalogs)

    output.mkdir(parents=True, exist_ok=True)
    for child in list(output.iterdir()):
        if child.name == ".git":
            continue
        if child.is_dir() and not child.is_symlink():
            shutil.rmtree(child)
        else:
            child.unlink()

    images_dir = output / "images"
    images_dir.mkdir(parents=True, exist_ok=True)

    button_size = extract_traffic_lights(catalogs, palette, images_dir)
    extract_panel_assets(root, catalogs, palette, images_dir)
    status_icons, dialog_icons, has_volume_pictures = extract_status_and_dialog_icons(root, catalogs, palette, images_dir)
    extract_dock_assets(root, catalogs, palette, images_dir, variant=variant)
    extract_controls(catalogs, palette, images_dir)
    extract_notification_center_assets(catalogs, images_dir)
    import make_theme
    make_theme.extract_dashboard_assets(root, images_dir)
    make_app_pictures(root, catalogs, variant, images_dir)

    if variant == "light" or arguments.light_theme is None:
        day_wp, night_wp = extract_wallpapers(root, output)
        wallpaper_name = day_wp if variant == "light" else night_wp
        font_family, display_font_family = extract_fonts(root, output)
    else:
        link_dark_shared_assets(arguments.light_theme, output)
        wallpapers_dir = arguments.light_theme / "wallpapers"
        night_wp = "Mojave Night.jpg"
        if wallpapers_dir.is_dir() and not (wallpapers_dir / night_wp).is_file():
            pics = sorted(p.name for p in wallpapers_dir.glob("*.jpg"))
            night_wp = pics[-1] if pics else night_wp
        wallpaper_name = night_wp
        if not (arguments.light_theme / "fonts").is_dir():
            font_family, display_font_family = extract_fonts(root, arguments.light_theme)
        else:
            font_family, display_font_family = detect_font_families(output / "fonts")

    extract_login_assets(root, output, images_dir, wallpaper_name)
    copy_user_pictures(root, output)
    import make_app_assets
    app_asset_count = make_app_assets.populate_app_assets(
        root, images_dir, output,
        design_prefix="moj",
        is_dark=(variant == "dark"),
    )
    print(f"wrote {app_asset_count} app-assets into {output / 'app-assets'}")
    theme_text = build_theme_text(
        variant, palette, font_family, button_size, status_icons, dialog_icons, wallpaper_name,
        has_volume_pictures=has_volume_pictures, display_font_family=display_font_family,
    )
    (output / "theme.toml").write_text(theme_text)
    print(f"wrote Mojave {variant} theme into {output}")


if __name__ == "__main__":
    main()
