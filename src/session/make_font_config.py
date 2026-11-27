"""Writes the session's fontconfig file from the theme's [fonts.families] and
[fonts.rendering].

    python make_font_config.py SHELL-SETTINGS.json OUTPUT.conf

start-desktop points FONTCONFIG_FILE at OUTPUT, so every program of the
session reads it instead of the system's fonts.conf, which it includes: the
system's and the user's own settings all still apply. Only:

- the theme's families come first when a program asks for a kind of font
  (sans-serif, monospace, emoji) rather than a name. They are named before
  the system's file is read, because fontconfig puts each <prefer> just in
  front of the kind's name, so the first to be read stays first.
  For text in a language with its own fallback (fallback_by_language: Chinese
  in Chinese faces, not Japanese ones), a rule before the kinds' own puts
  that language's list in front, for the same reason.
- the theme's rendering (hinting, antialiasing) is set after it, so it wins.

A theme without either gets a file that only includes the system's: as if
the session did not set FONTCONFIG_FILE at all.
"""

import json
import os
import sys
from pathlib import Path
from xml.sax.saxutils import escape

import font_settings

# Where fontconfig reads its configuration when FONTCONFIG_FILE is not set.
SYSTEM_CONFIG = Path("/etc/fonts/fonts.conf")

HINT_STYLES = {"none": "hintnone", "slight": "hintslight", "medium": "hintmedium", "full": "hintfull"}


def fail(message):
    sys.exit(f"make_font_config: {message}")


def system_config(output):
    """The fontconfig file the session would read without this one: the one
    FONTCONFIG_FILE named before the session (start-desktop keeps it as
    DESKTOP_BEFORE_FONTCONFIG_FILE), else the system's."""
    before = os.environ.get("DESKTOP_BEFORE_FONTCONFIG_FILE")
    path = Path(before) if before else SYSTEM_CONFIG
    if path.resolve() == output.resolve():
        # A session started from inside another one of ours.
        path = SYSTEM_CONFIG
    if not path.is_file():
        fail(f"fontconfig's own configuration {path} is missing; is fontconfig installed?")
    return path


def alias(name, preferred):
    lines = ['  <alias binding="same">', f"    <family>{escape(name)}</family>", "    <prefer>"]
    lines += [f"      <family>{escape(family)}</family>" for family in preferred]
    lines += ["    </prefer>", "  </alias>"]
    return lines


def language_match(language, name, preferred):
    """For text in `language`, `preferred` in front of the kind `name`. Only
    the kind's own name is tested, so a family asked for by name keeps its
    place."""
    lines = ['  <match target="pattern">',
             f'    <test name="lang" compare="contains"><string>{escape(language)}</string></test>',
             f"    <test name=\"family\"><string>{escape(name)}</string></test>",
             '    <edit name="family" mode="prepend" binding="same">']
    lines += [f"      <string>{escape(family)}</string>" for family in preferred]
    lines += ["    </edit>", "  </match>"]
    return lines


def kind_names(generic):
    return [generic, *font_settings.GENERIC_SYNONYMS.get(generic, [])]


def edit(name, kind, value):
    return f'    <edit name="{name}" mode="assign"><{kind}>{value}</{kind}></edit>'


def rendering_match(chosen):
    """A <match> setting the theme's rendering on every font; [] for none."""
    edits = []
    if "hinting" in chosen:
        edits.append(edit("hinting", "bool", "false" if chosen["hinting"] == "none" else "true"))
        edits.append(edit("hintstyle", "const", HINT_STYLES[chosen["hinting"]]))
    if "antialiasing" in chosen:
        edits.append(edit("antialias", "bool", "false" if chosen["antialiasing"] == "none" else "true"))
        if chosen["antialiasing"] == "subpixel":
            edits.append(edit("rgba", "const", chosen["subpixel_order"]))
            edits.append(edit("lcdfilter", "const", "lcddefault"))
        else:
            edits.append(edit("rgba", "const", "none"))
    if not edits:
        return []
    return ['  <match target="font">', *edits, "  </match>"]


def font_config(theme, system_file):
    """The text of the session's fontconfig file."""
    lines = ['<?xml version="1.0"?>', '<!DOCTYPE fontconfig SYSTEM "urn:fontconfig:fonts.dtd">',
             "<!-- Written by make_font_config.py for the desktop session: the theme's fonts,",
             "     then the system's configuration, then the theme's rendering. -->", "<fontconfig>"]
    for language in font_settings.languages(theme):
        for generic, preferred in font_settings.families(theme, language).items():
            for name in kind_names(generic):
                lines += language_match(language, name, preferred)
    for generic, preferred in font_settings.families(theme).items():
        for name in kind_names(generic):
            lines += alias(name, preferred)
    lines.append(f"  <include>{escape(str(system_file))}</include>")
    lines += rendering_match(font_settings.rendering(theme))
    lines.append("</fontconfig>")
    return "\n".join(lines) + "\n"


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    settings_path, output = Path(sys.argv[1]), Path(sys.argv[2])
    with open(settings_path) as file:
        theme = json.load(file)["theme"]
    text = font_config(theme, system_config(output))
    # Replaced in one step: running programs may read it at any moment.
    temporary = output.with_name(output.name + ".new")
    temporary.write_text(text)
    temporary.replace(output)


if __name__ == "__main__":
    main()
