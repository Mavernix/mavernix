"""Builds the Snow Leopard theme's mouse pointers from the 10.6 installer.

    python make_snow_leopard_cursors.py WORK OUTPUT/snow-leopard

Like make_cursors.py, after make_icons.py. 10.6 keeps its pointers as
pictures in one size, in three places:

- CoreGraphics holds the arrow, the text beam and the wait cursor's frames,
  as RGBA pixels at the symbols in CORE_GRAPHICS_CURSORS;
- HIServices' "cursordata" holds PNG pictures: a big-endian header (version,
  count, an offset for each record), and in each record one or two pictures,
  an animation's frames under each other;
- WebCore's Resources hold a PNG for each of the CSS names.

Their shadows are drawn in. The hot spots are not in the files read here
(cursordata's are all zero). They are what 10.6's NSCursor answers for the
same pictures; WebCore's own, the wait cursors' and the text beam's were set
by hand.
"""

import argparse
import io
import struct
from pathlib import Path

from enlarge import doubled
from macho import MachO
from make_cursors import NAMES, NOMINAL_SIZES, POINTS_AT_NOMINAL, fail, frames_from_core_graphics, write_xcursor
from PIL import Image

THEME_NAME = "SnowLeopard"
FRAMEWORKS = "System/Library/Frameworks"
SERVICES = f"{FRAMEWORKS}/ApplicationServices.framework/Versions/A/Frameworks"
CORE_GRAPHICS = f"{SERVICES}/CoreGraphics.framework/Versions/A/CoreGraphics"
CURSOR_DATA = f"{SERVICES}/HIServices.framework/Versions/A/Resources/cursordata"
WEB_CURSORS = f"{FRAMEWORKS}/WebKit.framework/Versions/A/Frameworks/WebCore.framework/Versions/A/Resources"

FRAME_S = 1 / 30
WAIT_FRAME_S = 1 / 15

# Name in make_cursors.NAMES -> (symbol, side in pixels, frames, hot spot).
CORE_GRAPHICS_CURSORS = {
    "arrow": ("_CGXArrowCursorAlpha", 24, 1, (4, 3)),
    "ibeam": ("_CGXIBeamCursor", 16, 1, (4, 8)),
    "wait": ("_CGXWaitCursor", 32, 6, (16, 13)),
}
# -> (record in cursordata, frames, hot spot).
CURSOR_DATA_CURSORS = {
    "busybutclickable": (2, 15, (9, 9)),
    "copy": (3, 1, (4, 4)),
    "closedhand": (9, 1, (8, 8)),
    "openhand": (10, 1, (8, 8)),
    "pointinghand": (11, 1, (5, 0)),
    "resizewest": (15, 1, (8, 8)),
    "resizeeast": (16, 1, (8, 8)),
    "resizeleftright": (17, 1, (8, 8)),
    "resizenorth": (19, 1, (8, 8)),
    "resizesouth": (20, 1, (8, 8)),
    "resizeupdown": (21, 1, (8, 8)),
}
# -> (WebCore's picture, hot spot).
WEB_CORE_CURSORS = {
    "makealias": ("alias", (11, 3)),
    "cell": ("cell", (7, 7)),
    "contextualmenu": ("contextMenu", (3, 2)),
    "cross": ("crossHair", (11, 11)),
    "help": ("help", (8, 8)),
    "ibeamvertical": ("verticalText", (7, 7)),
    "move": ("move", (7, 7)),
    "notallowed": ("notAllowed", (11, 11)),
    "resizeeastwest": ("eastWestResize", (7, 7)),
    "resizenorthsouth": ("northSouthResize", (7, 7)),
    "resizenortheast": ("northEastResize", (14, 1)),
    "resizenorthwest": ("northWestResize", (0, 0)),
    "resizesoutheast": ("southEastResize", (14, 14)),
    "resizesouthwest": ("southWestResize", (1, 14)),
    "resizenortheastsouthwest": ("northEastSouthWestResize", (7, 7)),
    "resizenorthwestsoutheast": ("northWestSouthEastResize", (7, 7)),
    "zoomin": ("zoomIn", (7, 7)),
    "zoomout": ("zoomOut", (7, 7)),
}


def from_core_graphics(root):
    binary = MachO(root / CORE_GRAPHICS)
    addresses = {symbol.name: symbol.address for symbol in binary.symbols}
    for name, (symbol, side, frames, hot_spot) in CORE_GRAPHICS_CURSORS.items():
        if symbol not in addresses:
            fail(f"CoreGraphics has no {symbol}; is this Mac OS X 10.6's?")
        size = side * side * 4
        pixels = binary.bytes_at(addresses[symbol], size * frames)
        # Premultiplied, as WindowServer blends them.
        yield name, [Image.frombytes("RGBa", (side, side), pixels[at:at + size]).convert("RGBA")
                     for at in range(0, size * frames, size)], hot_spot, WAIT_FRAME_S


def from_cursor_data(root):
    data = (root / CURSOR_DATA).read_bytes()
    count = struct.unpack_from(">H", data, 2)[0]
    offsets = struct.unpack_from(f">{count}I", data, 4)
    for name, (record, frames, hot_spot) in CURSOR_DATA_CURSORS.items():
        start = data.find(b"\x89PNG", offsets[record])
        if start < 0:
            fail(f"cursordata has no picture for {name}")
        strip = Image.open(io.BytesIO(data[start:])).convert("RGBA")
        height = strip.height // frames
        yield name, [strip.crop((0, number * height, strip.width, (number + 1) * height))
                     for number in range(frames)], hot_spot, FRAME_S


def from_web_core(root):
    for name, (file_name, hot_spot) in WEB_CORE_CURSORS.items():
        picture = root / WEB_CURSORS / f"{file_name}Cursor.png"
        if not picture.is_file():
            fail(f"{picture} is missing")
        yield name, [Image.open(picture).convert("RGBA")], hot_spot, 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("work", type=Path)
    parser.add_argument("theme", type=Path)
    arguments = parser.parse_args()
    root = arguments.work / "root"
    icon_theme = arguments.theme / "share" / "icons" / THEME_NAME
    if not (icon_theme / "index.theme").is_file():
        fail(f"{icon_theme}/index.theme is missing; run make_icons.py first")
    target = icon_theme / "cursors"
    target.mkdir(parents=True, exist_ok=True)

    made = set()
    for source in (from_core_graphics, from_cursor_data, from_web_core):
        for name, pictures, (hot_x, hot_y), interval_s in source(root):
            cursor = {"width": pictures[0].width, "height": pictures[0].height, "hot_x": hot_x, "hot_y": hot_y,
                      "interval_s": interval_s if len(pictures) > 1 else 0,
                      "bitmaps": [(1.0, pictures), (2.0, [doubled(picture) for picture in pictures])]}
            names = NAMES[name]
            write_xcursor(target / names[0],
                          {size: frames_from_core_graphics(cursor, size / POINTS_AT_NOMINAL, None)
                           for size in NOMINAL_SIZES})
            for alias in names[1:]:
                (target / alias).unlink(missing_ok=True)
                (target / alias).symlink_to(names[0])
            made.add(name)
    if made != set(NAMES):
        fail(f"no picture was named for {', '.join(sorted(set(NAMES) - made))}")
    print(f"wrote {len(made)} pointers into {target}")


if __name__ == "__main__":
    main()
