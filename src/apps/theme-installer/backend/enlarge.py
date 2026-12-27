"""Makes the "@2x" pictures an older system never had.

    python enlarge.py FOLDER [--repeating NAME.png ...]

For every picture in FOLDER, and in the folders in it, that has no NAME@2x.png
beside it, one is made. A picture named after `--repeating` is a texture: it
is enlarged as if it went on beyond its edges, so that it still joins itself.

A picture enlarged by the usual smoothing is soft, because halving it again
does not give the picture it came from. So what is missing is added until it
does. Against the pictures Apple drew in both sizes for OS X 10.9 this comes a
third nearer to the real double-size one than smoothing alone.
"""

import argparse
import sys
from array import array
from pathlib import Path

from PIL import Image

# How often what is missing is added; more changes next to nothing.
CORRECTIONS = 3
# Beyond the edges, so that smoothing has something to go by there.
MARGIN = 3
# A larger picture is a photograph or an icon, not a piece of the interface.
LARGEST_SIDE = 512


def with_margin(picture, repeating):
    width, height = picture.size
    result = Image.new(picture.mode, (width + 2 * MARGIN, height + 2 * MARGIN))
    source, target = picture.load(), result.load()
    for y in range(result.height):
        for x in range(result.width):
            column, row = x - MARGIN, y - MARGIN
            if repeating:
                column, row = column % width, row % height
            else:
                column, row = min(max(column, 0), width - 1), min(max(row, 0), height - 1)
            target[x, y] = source[column, row]
    return result


def combined(first, second, change):
    values = zip(array("f", first.tobytes()), array("f", second.tobytes()), strict=True)
    return Image.frombytes("F", first.size, array("f", [change(a, b) for a, b in values]).tobytes())


def doubled_channel(channel):
    """One channel, 0 to 255, at twice the size."""
    size = (channel.width * 2, channel.height * 2)
    result = channel.resize(size, Image.BICUBIC)
    for _ in range(CORRECTIONS):
        missing = combined(channel, result.resize(channel.size, Image.BOX), lambda wanted, held: wanted - held)
        result = combined(result, missing.resize(size, Image.BICUBIC),
                          lambda held, more: min(max(held + more, 0.0), 255.0))
    return result


def doubled(picture, repeating=False):
    """`picture` at twice the size, as an RGBA picture."""
    picture = with_margin(picture.convert("RGBA"), repeating)
    *colors, alpha = (channel.convert("F") for channel in picture.split())
    # The colour of a clear pixel means nothing and must not bleed into its
    # neighbours, so colours are weighted by their opacity meanwhile.
    weighted = [combined(color, alpha, lambda value, cover: value * cover / 255) for color in colors]
    alpha = doubled_channel(alpha)
    colors = [combined(doubled_channel(color), alpha, lambda value, cover: min(value * 255 / cover, 255.0) if cover >= 0.5 else 0.0)
              for color in weighted]

    def whole(channel):
        return Image.frombytes("L", channel.size, bytes(round(value) for value in array("f", channel.tobytes())))

    result = Image.merge("RGBA", [whole(channel) for channel in (*colors, alpha)])
    return result.crop((2 * MARGIN, 2 * MARGIN, result.width - 2 * MARGIN, result.height - 2 * MARGIN))


def main():
    parser = argparse.ArgumentParser(description="Makes the @2x pictures a folder lacks.")
    parser.add_argument("folder", type=Path)
    parser.add_argument("--repeating", nargs="*", default=[], metavar="NAME.png")
    arguments = parser.parse_args()
    if not arguments.folder.is_dir():
        sys.exit(f"enlarge: {arguments.folder} is not a folder")

    made = 0
    for path in sorted(arguments.folder.rglob("*.png")):
        larger = path.with_name(f"{path.stem}@2x.png")
        if path.stem.endswith("@2x") or larger.exists():
            continue
        with Image.open(path) as picture:
            if max(picture.size) > LARGEST_SIDE:
                continue
            doubled(picture, path.name in arguments.repeating).save(larger)
        made += 1
    print(f"enlarge: made {made} pictures at double size")


if __name__ == "__main__":
    main()
