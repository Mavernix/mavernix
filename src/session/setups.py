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
    python setups.py remove SETUP                    one made by `create` or `copy`

Each prints one JSON object: the list as it is afterwards,

    { "running": "sea-lion-dark", "setups": [ ... ], "created": NAME,
      "restart": whether the shell must start again to show it }

or { "problem": "what went wrong" }. A change is written to the setup's
choices file, which the shell watches; mavernix-switch makes another run.
"""

import json
import os
import re
import sys
import tomllib
from pathlib import Path

from features import changes_for, chosen_variant, load_features, unmet_need, usual_variant
from settle_choices import read_table, state_path, write_table
from themes import find_theme
from toml_text import toml_text
from user_choices import (CONFIG_DIR, choices_path, desktop_names, find_desktop_config, held_choices_path,
                          laid_over, load_desktop_config, read_config_file, setup_config_path, setup_table, shared_part,
                          user_config_dir, with_strings, without_shared)

LONGEST_STRING = 60
# What a new setup can start as, by the features' `usual_from`.
VERSIONS = [f"10.{number}" for number in range(5, 15)]
LARGEST_STRINGS_FILE = 100_000


class Problem(Exception):
    """Something the user is told instead of the list."""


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
    folder = find_theme(config["theme"])
    with open(folder / "theme.toml", "rb") as file:
        theme = tomllib.load(file)
    background = theme.get("desktop", {}).get("background", {})
    picture = config.get("desktop", {}).get("picture", "")
    if picture and (folder / picture).is_file():
        background = {"image": picture}
    panel = theme.get("panel", {})
    frame = theme.get("window", {})
    shelf = theme.get("dock", {}).get("shelf", {})
    buttons = [frame.get("buttons", {}).get(name, {}).get("normal") for name in ("close", "minimize", "maximize")]
    on_left = config.get("window", {}).get("button_side") == "left"
    return {
        "theme_directory": str(folder),
        "background": background,
        "panel": panel.get("background", {}),
        "panel_text": panel.get("text_color", "#202020"),
        "window": theme.get("controls", {}).get("base_color", "#ffffff"),
        "title_bar": frame.get("titlebar", {}).get("background", {}),
        "buttons": [button for button in (buttons if on_left else buttons[::-1]) if button],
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
    with open(find_theme(config["theme"]) / "theme.toml", "rb") as file:
        return tomllib.load(file)


def describe(setup, desktops, features, neutral):
    config_path = find_desktop_config(setup)
    original = load_desktop_config(config_path)
    held = read_table(held_choices_path(config_path))
    config = laid_over(original, held or {})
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
        appearances.append({"name": desktop, "title": own.get("appearance", "Light" if desktop == setup else "Dark")})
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
        "strings": strings,
    }


def running_desktop():
    try:
        with open(os.environ["DESKTOP_SHELL_SETTINGS"]) as file:
            return json.load(file).get("desktop", "")
    except (KeyError, OSError, ValueError):
        return ""


def listed():
    features = load_features()
    neutral = neutral_strings()
    # A setup's desktops: itself and its other appearances.
    members = {}
    for desktop in desktop_names():
        members.setdefault(setup_config_path(find_desktop_config(desktop)).stem, []).append(desktop)
    setups = []
    for setup, desktops in members.items():
        try:
            setups.append(describe(setup, desktops, features, neutral))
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
    return {"running": running, "setups": setups, "versions": VERSIONS}


def known(setup):
    """`setup`, if there is one of that name."""
    path = find_desktop_config(setup) if re.fullmatch(r"[A-Za-z0-9._-]+", setup) else None
    if path is None or setup_config_path(path).stem != setup:
        raise Problem(f"There is no setup called “{setup}”.")
    return setup


def change(setup, changes):
    """Lays `changes`, by table and key, over what the user chose."""
    path = choices_path(find_desktop_config(setup))
    write_table(path, laid_over(held_choices(setup), changes))


def pick(setup, feature_name, variant):
    feature = load_features().get(feature_name)
    if feature is None or variant not in feature["variants"]:
        raise Problem("This choice is not available any more.")
    config = laid_over(load_desktop_config(find_desktop_config(known(setup))), held_choices(setup))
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
    return add_setup(known(setup), title, {}, as_in(version, setup) if version else {})


def as_in(version, setup):
    """The settings that have a setup behave as Macs of that version did,
    as far as its theme can."""
    features = load_features()
    config = load_desktop_config(find_desktop_config(setup))
    theme = theme_tables(config)
    changes = {}
    for name, feature in features.items():
        variant = usual_variant(feature, version)
        if variant and variant != chosen_variant(name, feature, config):
            changes = laid_over(changes, changes_for(name, feature, variant))
    # Needs are looked at last, when it is known what the others will be.
    wanted = laid_over(config, changes)
    for name, feature in features.items():
        variant = feature["variants"].get(usual_variant(feature, version))
        if variant is not None and unmet_need(variant, theme, wanted, features):
            changes = laid_over(changes, changes_for(name, feature, chosen_variant(name, feature, config)))
    return changes


def copy(setup, title):
    return add_setup(known(setup), title, held_choices(setup))


def add_setup(below, title, held, settings=None):
    """Writes a setup of the user's own, built on `below`, with its other
    appearances (the dark one) too. `settings` are part of the setup, `held`
    what the user has changed about it. Returns its name."""
    title = " ".join(title.split())[:LONGEST_STRING]
    if not title:
        raise Problem("Give the new setup a name.")
    base = re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-") or "setup"
    base = f"my-{base.removeprefix('my-')}"
    name, number = base, 2
    while find_desktop_config(name) is not None:
        name, number = f"{base}-{number}", number + 1
    configs = {name: {"based_on": below,
                      "setup": {"title": title, "description": "Your own setup.", "made_by_user": True},
                      **(settings or {})}}
    for desktop in desktop_names():
        path = find_desktop_config(desktop)
        if desktop != below and setup_config_path(path).stem == below:
            own = read_config_file(path)
            appearance = own.get("appearance", "Dark")
            ending = re.sub(r"[^a-z0-9]+", "-", appearance.lower()).strip("-") or "other"
            configs[f"{name}-{ending}"] = {**own, "based_on": name, "appearance": appearance}
    user_config_dir().mkdir(parents=True, exist_ok=True)
    if held:
        write_table(settings_file(name), held)
    for desktop, config in configs.items():
        (user_config_dir() / f"{desktop}.toml").write_text(
            "# Made in the Setups window. What you changed is in\n"
            f"# {settings_file(name)}.\n\n" + toml_text(config))
    return name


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


COMMANDS = {"list": (listed, 0), "pick": (pick, 3), "strings": (set_strings, 2), "load-strings": (load_strings, 2),
            "save-strings": (save_strings, 2), "reset": (reset, 1), "create": (create, 2, 3),
            "copy": (copy, 2), "remove": (remove, 1)}
# Read only as the shell starts: the config's texts, and a setup's own values.
NEED_RESTART = {"strings", "load-strings", "reset"}


def main(arguments):
    command, *counts = COMMANDS.get(arguments[0] if arguments else "", (None, 0))
    if command is None or len(arguments) - 1 not in counts:
        sys.exit(__doc__)
    try:
        created = command(*arguments[1:]) if command is not listed else None
        result = listed()
        if created is not None:
            result["created"] = created
        result["restart"] = arguments[0] in NEED_RESTART
    except (Problem, OSError) as problem:
        result = {"problem": str(problem)}
    print(json.dumps(result))


if __name__ == "__main__":
    main(sys.argv[1:])
