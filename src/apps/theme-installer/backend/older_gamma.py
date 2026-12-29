"""Pictures made for a gamma of 1.8, as they show on a display of 2.2.

Up to 10.6 the system's artwork is "generic RGB"; without the conversion it
comes out too dark. Measured against 10.6 itself.
"""

from PIL import Image

PICTURE_GAMMA = 1.8
DISPLAY_GAMMA = 2.2
LEVELS = [round(255 * (level / 255) ** (PICTURE_GAMMA / DISPLAY_GAMMA)) for level in range(256)]


def displayed(picture):
    """`picture` as an RGBA picture with the colours a display shows."""
    *colors, alpha = picture.convert("RGBA").split()
    return Image.merge("RGBA", [color.point(LEVELS) for color in colors] + [alpha])
