"""What the Setups window (src/apps/setups) shows and changes.

    python setups.py list
    python setups.py pick SETUP FEATURE VARIANT      make a variant hold
    python setups.py strings SETUP JSON              words for things, by name; "" for the setup's own
    python setups.py load-strings SETUP FILE.toml    every word a file holds
    python setups.py save-strings SETUP FILE.toml    the words that hold, as such a file
    python setups.py reset SETUP                     the setup as it came
    python setups.py create THEME_SETUP TITLE [10.8] a new setup on a theme, as that theme comes; with a
                                                     version, behaving as Macs of that time did
    python setups.py copy SETUP TITLE                a new setup from what holds now
    python setups.py remove SETUP                    one made by `create`, `copy` or `import`
    python setups.py app-icon SETUP APP ICON         an icon's name or a picture file; "" for the app's own
    python setups.py app-name SETUP APP NAME         "" for the app's own
    python setups.py app-shown SETUP APP yes|no      in the application grid, in every setup
    python setups.py icon-theme SETUP KEY NAME       KEY of [icons]; "" for the theme's own
    python setups.py part SETUP PART THEME           borrow a part from another theme; "" for the theme's own
    python setups.py icons-from SETUP OTHER          the icons and names the other setup has
    python setups.py export-icons SETUP FILE [pictures]  only its apps' icons and names
    python setups.py import-icons SETUP FILE         lays those of such a file over the setup's
    python setups.py export SETUP FILE [pictures]    the setup for others; with the user's own icon pictures
    python setups.py inspect FILE                    what such a file would add, before it does
    python setups.py import FILE TITLE               adds it (share_setups.py)

Each prints one JSON object: the list as it is afterwards,

    { "running": "sea-lion-dark", "setups": [ ... ], "created": NAME,
      "restart": whether the shell must start again to show it,
      "exported": { "file", "notes" }, "offered": what `inspect` found,
      "icons_added": { "icons", "names", "notes" } }

or { "problem": "what went wrong" }. A change is written to the setup's
choices file, which the shell watches; mavernix-switch makes another run.
What every setup shares (user_choices.py) is read from and written to the file
of the setup in use, which the others follow.
"""

import functools
import hashlib
import json
import os
import re
import shutil
import sys
import tomllib
from pathlib import Path

from features import changes_for, chosen_variant, load_features, unmet_need
from font_rendering import missing_clearstem_packages
from settle_choices import joined, read_table, state_path, write_table
from share_setups import (Problem, one_line, own_pictures, read_icons, read_shared, try_out, write_icons, write_shared)
from themes import PARTS, find_theme, read_theme, table_at
from toml_text import toml_text
from user_choices import (CONFIG_DIR, base_of, borrowed_parts, choices_path, desktop_names, find_desktop_config,
                          held_choices_path, is_shared, laid_over, load_desktop_config, read_config_file, settings_home,
                          setup_config_path, setup_table, shared_part, user_config_dir, with_strings, without_shared)

LONGEST_STRING = 60
# The parts of [parts] as the window shows them.
PART_TEXTS = {
    "window_buttons": ("Window Buttons", "The buttons that close, minimize and zoom a window."),
    "dock": ("Dock", "Its shelf, the lights under running apps and the trash. The apps’ icons stay."),
    "menu_bar": ("Menu Bar", "The bar at the top of the screen and its status icons."),
    "menus": ("Menus", "What opens from the menu bar, the Dock and the desktop."),
}
ICON_THEME_KEYS = ("programs", "dock_and_menu_bar")
# What a new setup can start as, by the features' `usual_from`.
VERSIONS = [f"10.{number}" for number in range(5, 15)]
LARGEST_STRINGS_FILE = 100_000


def readable(name):
    return " ".join(word[:1].upper() + word[1:] for word in name.split("-") if word)


def held_choices(setup):
    """The user's changes to a setup; stops at a damaged file, which would
    be lost if it were written over."""
    path = held_choices_path(find_desktop_config(setup))
    held = read_table(path)
    if held is None:
        raise Problem(f"{path} is damaged. Repair or delete it, then try again.")
    return held


def with_running_shared(setup, held):
    """`held`, a setup's changes, with what every setup shares as it is in
    the one in use: the setup's own file has that only once it is used."""
    path = find_desktop_config(running_desktop()) if running_desktop() else None
    if path is None or setup_config_path(path).stem == setup:
        return held
    shared = read_table(held_choices_path(path))
    return held if shared is None else joined(without_shared(held), shared_part(shared))


def neutral_strings():
    """Every word that can be changed, with its neutral text."""
    return read_config_file(CONFIG_DIR / "plain.toml").get("strings", {})


# What the little picture's Dock holds, and the folders of an icon theme where
# such icons are in colour.
PREVIEW_ICONS = ["system-file-manager", "web-browser", "utilities-terminal", "accessories-text-editor",
                 "preferences-system", "multimedia-audio-player"]
PREVIEW_ICON_FOLDERS = ["64x64/apps", "48x48/apps", "128x128/apps", "scalable/apps"]


def preview_icons(folder, icon_theme):
    """The files of PREVIEW_ICONS, from the theme's own icons or the system's."""
    themes = [folder / "share" / "icons" / icon_theme] + [
        Path("/usr/share/icons") / name for name in (icon_theme, "AdwaitaLegacy", "Adwaita", "hicolor")]
    found = []
    for name in PREVIEW_ICONS:
        places = (theme / size / f"{name}{ending}" for theme in themes for size in PREVIEW_ICON_FOLDERS
                  for ending in (".png", ".svg"))
        file = next((place for place in places if place.is_file()), None)
        if file is not None:
            found.append(str(file))
    return found


def first_color(*fills):
    """The first colour a fill or a list of colours gives."""
    for fill in fills:
        if isinstance(fill, dict):
            fill = fill.get("gradient", fill.get("color"))
        if isinstance(fill, list) and fill:
            fill = fill[len(fill) // 2]
        if isinstance(fill, str):
            return fill
    return "#d0d0d0c0"


def preview(config):
    """What the little picture of a desktop is drawn from."""
    folder = find_theme(config["theme"], borrowed_parts(config))
    theme = read_theme(folder)
    background = theme.get("desktop", {}).get("background", {})
    picture = config.get("desktop", {}).get("picture", "")
    if picture and (folder / picture).is_file():
        background = {"image": picture}
    panel = theme.get("panel", {})
    frame = theme.get("window", {})
    shelf = theme.get("dock", {}).get("shelf", {})
    on_left = config.get("window", {}).get("button_side") == "left"
    return {
        "theme_directory": str(folder),
        "background": background,
        "panel": panel.get("background", {}),
        "panel_text": panel.get("text_color", "#202020"),
        "window": theme.get("controls", {}).get("base_color", "#ffffff"),
        "title_bar": frame.get("titlebar", {}).get("background", {}),
        "buttons": button_fills(theme, on_left),
        "buttons_left": on_left,
        "dock": first_color(shelf.get("surface"), shelf.get("background")),
        "icons": preview_icons(folder, theme.get("icons", {}).get("theme", "")),
    }


def is_base(config_path):
    """Whether a setup is the one its theme comes with, which others build on."""
    own = read_config_file(config_path)
    below = own.get("based_on")
    if below is None:
        return True
    return own.get("theme", "") not in ("", load_desktop_config(find_desktop_config(below, beside=config_path))["theme"])


def theme_note(config):
    """The theme's own sentence about itself."""
    return theme_tables(config).get("theme", {}).get("description", "")


def theme_tables(config):
    return read_theme(find_theme(config["theme"], borrowed_parts(config)))


def lending_themes():
    """{theme: title}: the themes parts can be borrowed from, each named as
    the setup it comes with."""
    themes = {}
    for desktop in desktop_names():
        path = find_desktop_config(desktop)
        theme = load_desktop_config(path)["theme"]
        if theme != "plain" and setup_config_path(path).stem == desktop and is_base(path):
            themes.setdefault(theme, setup_table(path).get("title") or readable(desktop))
    return themes


def button_fills(theme, on_left):
    """The three window buttons from left to right."""
    table = table_at(theme, PARTS["window_buttons"]) or {}
    fills = [table.get(name, {}).get("normal") for name in ("close", "minimize", "maximize")]
    return [fill for fill in (fills if on_left else fills[::-1]) if fill]


@functools.cache
def part_look(part, theme_name, on_left):
    """What the picture of a theme's part is drawn from; None if it has none."""
    folder = find_theme(theme_name)
    theme = read_theme(folder)
    table = table_at(theme, PARTS[part])
    if table is None:
        return None
    look = {"theme_directory": str(folder)}
    if part == "window_buttons":
        look.update(fills=button_fills(theme, on_left), size=table.get("size", [16, 16]), spacing=table.get("spacing", 4))
    elif part == "dock":
        shelf = table.get("shelf", {})
        background = shelf.get("background")
        look.update(slab=shelf.get("shape") == "slab", color=first_color(shelf.get("surface"), background),
                    radius=background.get("radius", 0) if isinstance(background, dict) else 0)
    elif part == "menu_bar":
        look.update(background=table.get("background", {}), text_color=table.get("text_color", "#202020"))
    elif part == "menus":
        look.update(color=first_color(table.get("background")), radius=table.get("corner_radius", 0),
                    text_color=table.get("text_color", "#202020"), highlight=table.get("highlight", {}),
                    highlight_text_color=table.get("highlight_text_color", "#ffffff"))
    return look


def described_parts(config, original, lenders):
    """What the setup can borrow, from where, and a picture of each."""
    def lender_of(config, part):
        parts = config.get("parts")
        lender = parts.get(part, "") if isinstance(parts, dict) else ""
        return lender if lender in lenders and lender != config["theme"] else ""

    on_left = config.get("window", {}).get("button_side") == "left"
    shown = []
    for part, (title, summary) in PART_TEXTS.items():
        choices = []
        for lender in ["", *sorted((name for name in lenders if name != config["theme"]), key=lenders.get)]:
            wanted = borrowed_parts({**config, "parts": {part: lender}})
            look = part_look(part, wanted.get(part) or config["theme"], on_left)
            if look is not None:
                choices.append({"name": lender, "title": lenders.get(lender, ""), **look})
        shown.append({"name": part, "title": title, "summary": summary, "chosen": lender_of(config, part),
                      "original": lender_of(original, part), "choices": choices})
    return shown


def describe(setup, desktops, features, neutral, lenders):
    config_path = find_desktop_config(setup)
    original = load_desktop_config(config_path)
    held = read_table(held_choices_path(config_path))
    config = laid_over(original, with_running_shared(setup, held or {}))
    table = setup_table(config_path)

    theme = theme_tables(config)
    shown = []
    for name, feature in features.items():
        shown.append({
            "name": name,
            "title": feature["title"],
            "summary": feature["summary"],
            "area": feature["area"],
            "since": feature["since"],
            # Picked for one setup, it holds in all.
            "shared": any(shared_part(variant.get("set", {})) for variant in feature["variants"].values()),
            "chosen": chosen_variant(name, feature, config),
            "original": chosen_variant(name, feature, original),
            "variants": [{"name": key, "title": variant["title"], "summary": variant.get("summary", ""),
                          "since": variant.get("since", ""),
                          "blocked": unmet_need(variant, theme, config, features)} for key, variant in feature["variants"].items()],
        })
    # A feature is named with this setup's words.
    shown = with_strings(shown, config.get("strings", {}))
    strings = {name: {"neutral": text, "original": original.get("strings", {}).get(name, text),
                      "text": config.get("strings", {}).get(name, text)} for name, text in neutral.items()}
    appearances = []
    for desktop in desktops:
        own = read_config_file(find_desktop_config(desktop))
        member_cfg = laid_over(load_desktop_config(find_desktop_config(desktop)), held or {})
        member_theme = member_cfg.get("theme", "")
        member_theme_dir = str(find_theme(member_theme) or "") if member_theme else ""
        appearances.append({
            "name": desktop,
            "title": own.get("appearance", "Light" if desktop == setup else "Dark"),
            "theme": member_theme,
            "theme_dir": member_theme_dir,
            "picture": member_cfg.get("desktop", {}).get("picture", ""),
        })
    # The picture is of the appearance in use.
    running = running_desktop()
    if running in desktops:
        config = laid_over(load_desktop_config(find_desktop_config(running)), held or {})
    # The setup's own first.
    appearances.sort(key=lambda one: one["name"] != setup)
    return {
        "name": setup,
        "title": table.get("title") or readable(setup),
        "description": with_strings(table.get("description", ""), config.get("strings", {})),
        "own": config_path.parent == user_config_dir() and table.get("made_by_user", False),
        "changed": bool(without_shared(held or {})),
        "damaged": held is None,
        # Offered as the base of a new setup.
        "base": is_base(config_path),
        "theme_note": theme_note(original),
        "appearances": appearances,
        "preview": preview(config),
        "features": shown,
        "parts": described_parts(config, original, lenders),
        "strings": strings,
        "app_icons": chosen_texts(config, "app_icons"),
        "app_names": chosen_texts(config, "app_names"),
        "original_app_icons": chosen_texts(original, "app_icons"),
        "original_app_names": chosen_texts(original, "app_names"),
        # How many of them are picture files `export` asks about.
        "own_pictures": len(own_pictures(chosen_texts(config, "app_icons"))),
        "icon_themes": {key: config.get("icons", {}).get(key, "") for key in ICON_THEME_KEYS},
        "own_icon_theme": theme.get("icons", {}).get("theme", ""),
        "font": config.get("fonts", {}).get("family", "") if isinstance(config.get("fonts", {}), dict) else "",
        "original_font": (original.get("fonts", {}).get("family", "")
                          if isinstance(original.get("fonts", {}), dict) else ""),
        "clearstem_missing": missing_clearstem_packages(),
        "theme_dir": str(find_theme(config["theme"], borrowed_parts(config)) or "") if config.get("theme") else "",
    }


def chosen_texts(config, table):
    """A table of texts by name, without those set to nothing."""
    held = config.get(table, {})
    return {name: text for name, text in held.items() if isinstance(text, str) and text} if isinstance(held, dict) else {}


def running_desktop():
    try:
        with open(os.environ["DESKTOP_SHELL_SETTINGS"]) as file:
            return json.load(file).get("desktop", "")
    except (KeyError, OSError, ValueError):
        return ""


def listed():
    features = load_features()
    neutral = neutral_strings()
    lenders = lending_themes()
    # A setup's desktops: itself and its other appearances.
    members = {}
    for desktop in desktop_names():
        members.setdefault(setup_config_path(find_desktop_config(desktop)).stem, []).append(desktop)
    setups = []
    for setup, desktops in members.items():
        try:
            setups.append(describe(setup, desktops, features, neutral, lenders))
        except (OSError, ValueError, SystemExit) as error:
            print(f"setups: leaving out {setup}: {error}", file=sys.stderr)
    # The plain desktop is for the time before the first import.
    running = running_desktop()

    def is_plain(one):
        return load_desktop_config(find_desktop_config(one["name"])).get("theme") == "plain"
    if not all(is_plain(one) for one in setups):
        setups = [one for one in setups if not is_plain(one) or running in members[one["name"]]]

    def order(setup):
        config = read_config_file(find_desktop_config(setup["name"]))
        return setup["own"], config.get("setup", {}).get("order", 50), setup["title"]
    setups.sort(key=order)
    return {"running": running, "setups": setups, "versions": VERSIONS, "hidden_apps": hidden_apps()}


def hidden_apps():
    """The programs not in the application grid, the same in every setup:
    what the one in use says, since the others follow it."""
    path = find_desktop_config(running_desktop() or "plain")
    if path is None:
        return []
    config = laid_over(load_desktop_config(path), read_table(held_choices_path(path)) or {})
    return config.get("app_grid", {}).get("hidden", [])


def known(setup):
    """`setup`, if there is one of that name."""
    path = find_desktop_config(setup) if re.fullmatch(r"[A-Za-z0-9._-]+", setup) else None
    if path is None or setup_config_path(path).stem != setup:
        raise Problem(f"There is no setup called “{setup}”.")
    return setup


def change(setup, changes):
    """Lays `changes`, by table and key, over what the user chose; what every
    setup shares in the one in use, from where the others take it over."""
    shared = {table: {key: value for key, value in keys.items() if is_shared(table, key)}
              for table, keys in changes.items()}
    own = {table: {key: value for key, value in keys.items() if not is_shared(table, key)}
           for table, keys in changes.items()}
    running = find_desktop_config(running_desktop()) if running_desktop() else None
    for name, part in ((setup_config_path(running).stem if running else setup, shared), (setup, own)):
        part = {table: keys for table, keys in part.items() if keys}
        if part:
            write_table(choices_path(find_desktop_config(name)), laid_over(held_choices(name), part))


def pick(setup, feature_name, variant):
    feature = load_features().get(feature_name)
    if feature is None or variant not in feature["variants"]:
        raise Problem("This choice is not available any more.")
    config = laid_over(load_desktop_config(find_desktop_config(known(setup))),
                       with_running_shared(setup, held_choices(setup)))
    reason = unmet_need(feature["variants"][variant], theme_tables(config), config, load_features())
    if reason:
        raise Problem(with_strings(reason, config.get("strings", {})))
    change(setup, changes_for(feature_name, feature, variant))


def set_strings(setup, text):
    try:
        wanted = json.loads(text)
    except ValueError as error:
        raise Problem("The words could not be read.") from error
    if not isinstance(wanted, dict) or not all(isinstance(word, str) for word in wanted.values()):
        raise Problem("The words could not be read.")
    known(setup)
    held = held_choices(setup)
    words = dict(held["strings"]) if isinstance(held.get("strings"), dict) else {}
    original = load_desktop_config(find_desktop_config(setup)).get("strings", {})
    for name, word in wanted.items():
        if name not in neutral_strings():
            raise Problem(f"There is no word called “{name}”.")
        word = " ".join(word.split())
        if len(word) > LONGEST_STRING:
            raise Problem(f"A word can have {LONGEST_STRING} letters at most.")
        if word and word != original.get(name):
            words[name] = word
        else:
            words.pop(name, None)
    held.pop("strings", None)
    if words:
        held["strings"] = words
    write_table(choices_path(find_desktop_config(setup)), held)


def load_strings(setup, file_name):
    """The words of a TOML file, in a [strings] table or by themselves."""
    path = Path(file_name)
    try:
        if path.stat().st_size > LARGEST_STRINGS_FILE:
            raise Problem(f"{path.name} is too large for a file of words.")
        held = tomllib.loads(path.read_text())
    except OSError as error:
        raise Problem(f"Could not read {path.name}: {error.strerror}.") from error
    except ValueError as error:
        raise Problem(f"{path.name} is not a file of words: {error}.") from error
    held = held.get("strings", held)
    words = {name: " ".join(text.split()) for name, text in held.items()
             if name in neutral_strings() and isinstance(text, str) and 0 < len(text.strip()) <= LONGEST_STRING} \
        if isinstance(held, dict) else {}
    if not words:
        raise Problem(f"{path.name} holds none of the words that can be changed.")
    change(known(setup), {"strings": words})


def save_strings(setup, file_name):
    config = laid_over(load_desktop_config(find_desktop_config(known(setup))), held_choices(setup))
    words = {name: config.get("strings", {}).get(name, text) for name, text in neutral_strings().items()}
    try:
        Path(file_name).write_text("# Words for Mavernix (Setups, Words, Load File).\n" + toml_text({"strings": words}))
    except OSError as error:
        raise Problem(f"Could not write {file_name}: {error.strerror}.") from error


def reset(setup):
    write_table(choices_path(find_desktop_config(known(setup))), shared_part(held_choices(setup)))


def create(setup, title, version=""):
    if version and version not in VERSIONS:
        raise Problem(f"There is no version {version} to start as.")
    return add_setup(known(setup), title, {}, version)


def set_app_text(setup, table, app, text):
    """Makes `text` hold for `app` in [app_icons] or [app_names]; "" for the
    app's own."""
    held = held_choices(known(setup))
    original = chosen_texts(load_desktop_config(find_desktop_config(setup)), table)
    texts = dict(held[table]) if isinstance(held.get(table), dict) else {}
    if text == original.get(app, ""):
        texts.pop(app, None)
    else:
        texts[app] = text
    held.pop(table, None)
    if texts:
        held[table] = texts
    write_table(choices_path(find_desktop_config(setup)), held)


def set_app_icon(setup, app, icon):
    set_app_text(setup, "app_icons", app, icon)


def set_app_name(setup, app, name):
    set_app_text(setup, "app_names", app, " ".join(name.split())[:LONGEST_STRING])


def set_app_shown(setup, app, shown):
    hidden = [one for one in hidden_apps() if one != app] + ([] if shown == "yes" else [app])
    change(known(setup), {"app_grid": {"hidden": hidden}})


def set_font(setup, family):
    """Sets [fonts].family for a setup; empty string restores the theme default."""
    family = " ".join(family.split())[:LONGEST_STRING]
    held = held_choices(known(setup))
    original_fonts = load_desktop_config(find_desktop_config(setup)).get("fonts", {})
    original_family = original_fonts.get("family", "") if isinstance(original_fonts, dict) else ""
    fonts = dict(held["fonts"]) if isinstance(held.get("fonts"), dict) else {}
    fonts.pop("family", None)
    if family and family != original_family:
        fonts["family"] = family
    held.pop("fonts", None)
    if fonts:
        held["fonts"] = fonts
    write_table(choices_path(find_desktop_config(setup)), held)


def set_icon_theme(setup, key, name):
    if key not in ICON_THEME_KEYS:
        raise Problem(f"There is no icon theme for “{key}”.")
    held = held_choices(known(setup))
    icons = dict(held["icons"]) if isinstance(held.get("icons"), dict) else {}
    original = load_desktop_config(find_desktop_config(setup)).get("icons", {}).get(key, "")
    icons.pop(key, None)
    if name != original:
        icons[key] = name
    held.pop("icons", None)
    if icons:
        held["icons"] = icons
    write_table(choices_path(find_desktop_config(setup)), held)


def set_part(setup, part, theme):
    if part not in PARTS:
        raise Problem(f"There is no part called “{part}”.")
    if theme and theme not in lending_themes():
        raise Problem("That theme is not installed any more.")
    held = held_choices(known(setup))
    original = load_desktop_config(find_desktop_config(setup))
    if theme == original["theme"]:
        theme = ""
    parts = dict(held["parts"]) if isinstance(held.get("parts"), dict) else {}
    parts.pop(part, None)
    if theme != original.get("parts", {}).get(part, ""):
        parts[part] = theme
    held.pop("parts", None)
    if parts:
        held["parts"] = parts
    write_table(choices_path(find_desktop_config(setup)), held)


def icons_from(setup, other):
    """The other setup's icons and names in place of this one's. They are
    copied: what is changed in one later stays there."""
    held = held_choices(known(setup))
    original = load_desktop_config(find_desktop_config(setup))
    config = laid_over(load_desktop_config(find_desktop_config(known(other))), held_choices(other))
    for table in ("app_icons", "app_names"):
        wanted, own = chosen_texts(config, table), chosen_texts(original, table)
        texts = {app: wanted.get(app, "") for app in {**own, **wanted} if wanted.get(app, "") != own.get(app, "")}
        held.pop(table, None)
        if texts:
            held[table] = texts
    write_table(choices_path(find_desktop_config(setup)), held)


def export(setup, file_name, pictures=""):
    """Writes the setup as a file for others: what it changes about the
    desktop its theme comes with, and the user's changes on top."""
    path = find_desktop_config(known(setup))
    # Habits too, as far as they may go along (PORTABLE): the Dock's
    # magnification is part of what somebody shares. The rest stays here.
    held = with_running_shared(setup, held_choices(setup))
    layers, behaves_as = [], ""
    base = path
    while not is_base(base):
        own = read_config_file(base)
        layers.insert(0, {key: value for key, value in own.items() if key not in ("based_on", "setup", "theme", "appearance")})
        behaves_as = behaves_as or own.get("setup", {}).get("behaves_as", "")
        base = base_of(base, own)
    settings = {}
    for layer in [*layers, held]:
        settings = laid_over(settings, layer)
    table = setup_table(path)
    config = laid_over(load_desktop_config(path), held)
    neutral = neutral_strings()
    about = {
        "title": table.get("title") or readable(setup),
        "description": with_strings(table.get("description", ""), config.get("strings", {})),
        "base": base.stem,
        "base_title": setup_table(base).get("title") or readable(base.stem),
        **({"behaves_as": behaves_as} if behaves_as else {}),
    }
    strings = {name: text for name, text in settings.pop("strings", {}).items() if name in neutral and text}
    notes = write_shared(file_name, about, settings, chosen_texts(config, "app_icons"), chosen_texts(config, "app_names"),
                         strings, pictures == "pictures")
    return {"exported": {"file": file_name, "notes": notes}}


def export_icons(setup, file_name, pictures=""):
    path = find_desktop_config(known(setup))
    config = laid_over(load_desktop_config(path), held_choices(setup))
    icons, names = chosen_texts(config, "app_icons"), chosen_texts(config, "app_names")
    if not icons and not names:
        raise Problem("No app has an icon or a name of its own here yet.")
    title = setup_table(path).get("title") or readable(setup)
    return {"exported": {"file": file_name,
                         "notes": write_icons(file_name, title, icons, names, pictures == "pictures")}}


def import_icons(setup, file_name):
    """Lays the icons and names of a file over the setup's own."""
    found = read_icons(file_name)
    # First, so that a damaged choices file ends it before anything is written.
    held_choices(known(setup))
    folder = pictures_dir() / setup
    copies = {}
    for picture, data in found["pictures"].items():
        # By what is in it: the same file twice adds nothing.
        copies[picture] = folder / (hashlib.sha256(data).hexdigest()[:20] + Path(picture).suffix.lower())
        folder.mkdir(parents=True, exist_ok=True)
        copies[picture].write_bytes(data)
    icons = {app: str(copies.get(icon, icon)) for app, icon in found["app_icons"].items()}
    changes = {"app_icons": icons, "app_names": found["app_names"]}
    change(setup, changes)
    return {"icons_added": {"icons": len(icons), "names": len(found["app_names"]), "notes": found["notes"]}}


def inspect(file_name):
    found = read_shared(file_name, neutral_strings())
    titles = {setup_table(find_desktop_config(name)).get("title") for name in desktop_names()}
    title, number = found["title"], 2
    while title in titles:
        title, number = f"{found['title']} {number}", number + 1
    return {"offered": {"file": file_name, "title": title, "description": found["description"],
                        "theme": found["base_title"], "behaves_as": found["behaves_as"],
                        "icons": len(found["app_icons"]), "names": len(found["app_names"]), "notes": found["notes"]}}


def import_setup(file_name, title):
    # Looked at anew: the file may be another one since inspect().
    found = read_shared(file_name, neutral_strings())
    configs = new_configs(found["base"], one_line(title) or found["title"], found["behaves_as"],
                          found["description"] or "Your own setup.", found["settings"])
    name = next(iter(configs))
    folder = pictures_dir() / name
    configs[name].update({
        "app_icons": {app: str(folder / icon.removeprefix("icons/")) if icon in found["pictures"] else icon
                      for app, icon in found["app_icons"].items()},
        "app_names": found["app_names"],
    })
    try_out(configs)
    try:
        if found["pictures"]:
            folder.mkdir(parents=True)
            for picture, data in found["pictures"].items():
                (folder / picture.removeprefix("icons/")).write_bytes(data)
        write_configs(configs)
    except OSError:
        # All of it or nothing.
        for desktop in configs:
            (user_config_dir() / f"{desktop}.toml").unlink(missing_ok=True)
        shutil.rmtree(folder, ignore_errors=True)
        raise
    return name


def pictures_dir():
    """Where the icon pictures of imported setups are kept, a folder for each."""
    return user_config_dir().with_name("setup-icons")


def copy(setup, title):
    return add_setup(known(setup), title, held_choices(setup))


def add_setup(below, title, held, version=""):
    """Writes a setup of the user's own, built on `below`, with its other
    appearances (the dark one) too. `held` is what the user has changed about
    it. Of `version` only the name is written: what it means is looked up each
    time (user_choices.py), so it holds for features that come later too.
    Returns its name."""
    configs = new_configs(below, title, version)
    name = next(iter(configs))
    if held:
        write_table(settings_file(name), held)
    write_configs(configs)
    return name


def new_configs(below, title, version="", description="Your own setup.", settings=None):
    """The configs of a new setup on `below`, by name, the setup's own first."""
    title = " ".join(title.split())[:LONGEST_STRING]
    if not title:
        raise Problem("Give the new setup a name.")
    base = re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-") or "setup"
    base = f"my-{base.removeprefix('my-')}"
    name, number = base, 2
    while find_desktop_config(name) is not None or (pictures_dir() / name).exists() or settings_file(name).exists():
        name, number = f"{base}-{number}", number + 1
    configs = {name: {"based_on": below,
                      "setup": {"title": title, "description": description, "made_by_user": True,
                                **({"behaves_as": version} if version else {})},
                      **(settings or {})}}
    for desktop in desktop_names():
        path = find_desktop_config(desktop)
        if desktop != below and setup_config_path(path).stem == below:
            own = read_config_file(path)
            appearance = own.get("appearance", "Dark")
            ending = re.sub(r"[^a-z0-9]+", "-", appearance.lower()).strip("-") or "other"
            configs[f"{name}-{ending}"] = {**own, "based_on": name, "appearance": appearance}
    return configs


def write_configs(configs):
    user_config_dir().mkdir(parents=True, exist_ok=True)
    name = next(iter(configs))
    # The setup itself last: the others are nothing without it, and are not
    # offered before it is there.
    for desktop, config in reversed(configs.items()):
        (user_config_dir() / f"{desktop}.toml").write_text(
            "# Made in the Setups window. What you changed is in\n"
            f"# {settings_file(name)}.\n\n" + toml_text(config))


def settings_file(name):
    return state_path().with_name(f"{name}.json")


def remove(setup):
    path = find_desktop_config(known(setup))
    if path.parent != user_config_dir() or not setup_table(path).get("made_by_user", False):
        raise Problem("Only setups you made yourself can be removed.")
    members = [desktop for desktop in desktop_names() if setup_config_path(find_desktop_config(desktop)).stem == setup]
    for desktop in desktop_names():
        config_path = find_desktop_config(desktop)
        if desktop not in members and read_config_file(config_path).get("based_on") in members:
            raise Problem(f"“{setup_table(config_path).get('title', readable(desktop))}” builds on this setup. "
                          "Remove that one first.")
    if running_desktop() in members:
        raise Problem("This setup is in use. Switch to another one first.")
    choices = choices_path(path)
    # The setup itself last: the others are based on it.
    for desktop in sorted(members, key=lambda one: one == setup):
        find_desktop_config(desktop).unlink()
    choices.unlink(missing_ok=True)
    # The pictures it was imported with, unless another setup took them over.
    folder = pictures_dir() / setup
    if folder.is_dir() and not any(f"{folder}/" in file.read_text(errors="replace") for file in
                                   [*settings_home().glob("*.json"), *user_config_dir().glob("*.toml")]):
        shutil.rmtree(folder)


COMMANDS = {"list": (listed, 0), "pick": (pick, 3), "strings": (set_strings, 2), "load-strings": (load_strings, 2),
            "save-strings": (save_strings, 2), "reset": (reset, 1), "create": (create, 2, 3),
            "copy": (copy, 2), "remove": (remove, 1), "app-icon": (set_app_icon, 3), "app-name": (set_app_name, 3),
            "app-shown": (set_app_shown, 3), "icon-theme": (set_icon_theme, 3), "part": (set_part, 3),
            "icons-from": (icons_from, 2), "font": (set_font, 2),
            "export": (export, 2, 3), "inspect": (inspect, 1), "import": (import_setup, 2),
            "export-icons": (export_icons, 2, 3), "import-icons": (import_icons, 2)}
# Read only as the shell starts: the config's texts, and a setup's own values.
NEED_RESTART = {"strings", "load-strings", "reset", "icon-theme", "part", "font"}
PICK_NEED_RESTART = {"font_rendering"}


def main(arguments):
    command, *counts = COMMANDS.get(arguments[0] if arguments else "", (None, 0))
    if command is None or len(arguments) - 1 not in counts:
        sys.exit(__doc__)
    try:
        done = command(*arguments[1:]) if command is not listed else None
        result = listed()
        if isinstance(done, dict):
            result.update(done)
        elif done is not None:
            result["created"] = done
        result["restart"] = (
            arguments[0] in NEED_RESTART
            or (arguments[0] == "pick" and len(arguments) >= 3 and arguments[2] in PICK_NEED_RESTART)
        )
    except (Problem, OSError) as problem:
        result = {"problem": str(problem)}
    print(json.dumps(result))


if __name__ == "__main__":
    main(sys.argv[1:])
