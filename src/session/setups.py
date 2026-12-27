"""What the Setups window (src/apps/setups) shows and changes.

    python setups.py list
    python setups.py pick SETUP FEATURE VARIANT      make a variant hold
    python setups.py strings SETUP JSON              words for things, by name; "" for the setup's own
    python setups.py load-strings SETUP FILE.toml    every word a file holds
    python setups.py save-strings SETUP FILE.toml    the words that hold, as such a file
    python setups.py reset SETUP                     the setup as it came
    python setups.py copy SETUP TITLE                a new setup from what holds now
    python setups.py remove SETUP                    one made by `copy`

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

from features import changes_for, chosen_variant, load_features
from settle_choices import read_table, state_path, write_table
from themes import find_theme
from toml_text import toml_text
from user_choices import (CONFIG_DIR, choices_path, desktop_names, find_desktop_config, held_choices_path,
                          laid_over, load_desktop_config, read_config_file, setup_config_path, setup_table, shared_part, user_config_dir, with_strings,
                          without_shared)

LONGEST_STRING = 60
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
    return {
        "theme_directory": str(folder),
        "background": background,
        "panel": panel.get("background", {}),
        "panel_text": panel.get("text_color", "#202020"),
        "window": theme.get("app_store", {}).get("background", "#ffffff"),
        "buttons_left": config.get("window", {}).get("button_side") == "left",
    }


def describe(setup, desktops, features, neutral):
    config_path = find_desktop_config(setup)
    original = load_desktop_config(config_path)
    held = read_table(held_choices_path(config_path))
    config = laid_over(original, held or {})
    table = setup_table(config_path)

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
                          "since": variant.get("since", "")} for key, variant in feature["variants"].items()],
        })
    strings = {name: {"neutral": text, "original": original.get("strings", {}).get(name, text),
                      "text": config.get("strings", {}).get(name, text)} for name, text in neutral.items()}
    appearances = []
    for desktop in desktops:
        own = read_config_file(find_desktop_config(desktop))
        appearances.append({"name": desktop, "title": own.get("appearance", "Light" if desktop == setup else "Dark")})
    # The setup's own first.
    appearances.sort(key=lambda one: one["name"] != setup)
    return {
        "name": setup,
        "title": table.get("title") or readable(setup),
        "description": with_strings(table.get("description", ""), config.get("strings", {})),
        "own": config_path.parent == user_config_dir() and table.get("made_by_user", False),
        "changed": bool(without_shared(held or {})),
        "damaged": held is None,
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

    def order(setup):
        config = read_config_file(find_desktop_config(setup["name"]))
        return setup["own"], config.get("setup", {}).get("order", 50), setup["title"]
    setups.sort(key=order)
    return {"running": running_desktop(), "setups": setups}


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
    change(known(setup), changes_for(feature_name, feature, variant))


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


def copy(setup, title):
    title = " ".join(title.split())[:LONGEST_STRING]
    if not title:
        raise Problem("Give the new setup a name.")
    base = re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-") or "setup"
    base = f"my-{base}"
    name, number = base, 2
    while find_desktop_config(name) is not None:
        name, number = f"{base}-{number}", number + 1
    held = held_choices(known(setup))
    # The look in use, if it is one of the setup's other appearances.
    below = setup
    running = running_desktop()
    if running and running != setup and find_desktop_config(running) is not None \
            and setup_config_path(find_desktop_config(running)).stem == setup:
        below = running
    config = {"based_on": below,
              "setup": {"title": title, "description": "Your own setup.", "made_by_user": True}}
    user_config_dir().mkdir(parents=True, exist_ok=True)
    write_table(settings_file(name), held)
    (user_config_dir() / f"{name}.toml").write_text(
        "# Made in the Setups window. What you changed is in\n"
        f"# {settings_file(name)}.\n\n" + toml_text(config))
    return name


def settings_file(name):
    return state_path().with_name(f"{name}.json")


def remove(setup):
    path = find_desktop_config(known(setup))
    if path.parent != user_config_dir() or not setup_table(path).get("made_by_user", False):
        raise Problem("Only setups you made yourself can be removed.")
    for desktop in desktop_names():
        config_path = find_desktop_config(desktop)
        if desktop != setup and read_config_file(config_path).get("based_on") == setup:
            raise Problem(f"“{setup_table(config_path).get('title', readable(desktop))}” builds on this setup. "
                          "Remove that one first.")
    running = running_desktop()
    if running == setup:
        raise Problem("This setup is in use. Switch to another one first.")
    choices = choices_path(path)
    path.unlink()
    choices.unlink(missing_ok=True)


COMMANDS = {"list": (listed, 0), "pick": (pick, 3), "strings": (set_strings, 2), "load-strings": (load_strings, 2),
            "save-strings": (save_strings, 2), "reset": (reset, 1), "copy": (copy, 2), "remove": (remove, 1)}
# Read only as the shell starts: the config's texts, and a setup's own values.
NEED_RESTART = {"strings", "load-strings", "reset"}


def main(arguments):
    command, count = COMMANDS.get(arguments[0] if arguments else "", (None, 0))
    if command is None or len(arguments) - 1 != count:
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
