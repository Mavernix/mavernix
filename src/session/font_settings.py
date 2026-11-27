"""The theme's [fonts] as programs outside the desktop need them: point
sizes for GTK and Qt, the families a program gets when it asks for a kind of
font (sans-serif, monospace) rather than a name, and how text is drawn.

docs/themes/README.md describes the keys. Every function takes the theme as
make_shell_config.py writes it (based_on already resolved) and returns None,
or an empty result, for what the theme leaves out: programs then keep the
system's own choice.
"""

import sys

# Theme sizes are pixels; GTK and Qt font sizes are points at 96 pixels per inch.
POINTS_PER_PIXEL = 72 / 96

# [fonts.families] keys, and the name programs ask fontconfig for.
GENERIC_FAMILIES = {
    "sans_serif": "sans-serif",
    "serif": "serif",
    "monospace": "monospace",
    "system_ui": "system-ui",
    "emoji": "emoji",
}

# Other names programs ask for the same kinds by. fontconfig turns them into
# its own names only after the session's rules are read, too late for
# those, so each gets the kind's families itself. Qt asks for "Sans Serif"
# for its interface font (QGenericUnixTheme), GTK and Pango for "Sans" and "mono";
# web pages ask for -apple-system and BlinkMacSystemFont for the system's.
GENERIC_SYNONYMS = {
    "sans-serif": ["sans"],
    "monospace": ["mono"],
    "system-ui": ["Sans Serif", "-apple-system", "BlinkMacSystemFont"],
}

HINTING_CHOICES = ("none", "slight", "medium", "full")
ANTIALIASING_CHOICES = ("none", "grayscale", "subpixel")
SUBPIXEL_ORDERS = ("rgb", "bgr", "vrgb", "vbgr")


def fail(message):
    sys.exit(f"font_settings: {message}")


def font_points(font):
    """A font's size in points, rounded to hundredths; None without a size."""
    if not font or not font.get("size"):
        return None
    return round(font["size"] * POINTS_PER_PIXEL, 2)


def font_name(font, bold=None):
    """GTK's (Pango's) name for a font: "Lucida Grande Bold 9.75"; None if
    it lacks a family or a size. `bold` overrides the font's own."""
    points = font_points(font)
    if points is None or not font.get("family"):
        return None
    is_bold = font.get("bold", False) if bold is None else bold
    return f"{font['family']}{' Bold' if is_bold else ''} {points:g}"


def named_font(theme, role):
    """The [fonts] value for `role` ("monospace"), if it is a font."""
    font = theme.get("fonts", {}).get(role)
    return font if isinstance(font, dict) and font.get("family") else None


def family_table(theme):
    table = theme.get("fonts", {}).get("families", {})
    if not isinstance(table, dict):
        fail("[fonts] families must be a table of lists of family names")
    return table


def family_list(value, key):
    if not isinstance(value, list) or not all(isinstance(name, str) for name in value):
        fail(f"[fonts.families] {key} must be a list of family names")
    return value


def languages(theme):
    """{ "zh-cn": ["Heiti SC"], … } from [fonts.families] fallback_by_language:
    families tried before `fallback` for text in that language."""
    by_language = family_table(theme).get("fallback_by_language", {})
    if not isinstance(by_language, dict):
        fail("[fonts.families] fallback_by_language must be a table of lists of family names")
    return {language: family_list(names, f"fallback_by_language.{language}")
            for language, names in by_language.items()}


def families(theme, language=None):
    """{ "sans-serif": ["Helvetica", …, fallback…], … } from [fonts.families].

    `fallback` is tried after each kind's own families, for characters they
    lack (Japanese, emoji); it is not a kind of its own. With a `language`,
    that language's own fallback (fallback_by_language) comes before it.
    """
    table = family_table(theme)
    fallback = family_list(table.get("fallback", []), "fallback")
    if language is not None:
        fallback = languages(theme).get(language, []) + fallback
    chosen = {}
    for key, generic in GENERIC_FAMILIES.items():
        names = table.get(key)
        if names is None:
            continue
        names = family_list(names, key)
        chosen[generic] = list(dict.fromkeys(names + fallback))
    return chosen


def rendering(theme):
    """{ "hinting": …, "antialiasing": …, "subpixel_order": … } from
    [fonts.rendering], only the keys it has. A wrong value fails."""
    table = theme.get("fonts", {}).get("rendering", {})
    chosen = {}
    for key, choices in (("hinting", HINTING_CHOICES), ("antialiasing", ANTIALIASING_CHOICES),
                         ("subpixel_order", SUBPIXEL_ORDERS)):
        if key not in table:
            continue
        if table[key] not in choices:
            fail(f'[fonts.rendering] {key} is "{table[key]}"; it must be one of {", ".join(choices)}')
        chosen[key] = table[key]
    if chosen.get("antialiasing") == "subpixel":
        chosen.setdefault("subpixel_order", "rgb")
    return chosen
