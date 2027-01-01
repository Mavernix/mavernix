"""The user's own changes to a desktop config, and laying them over it.

The shell writes what the user changes to $XDG_CONFIG_HOME/mavernix/NAME.json,
holding only what differs, shaped like the config:

    { "dock": { "groups": [["foot", "featherpad"]] } }

A config with `based_on` is laid over another. If it has a [setup] table it is
a setup (docs/features.md), with a choices file of its own; without one it is
another appearance of the setup below it, such as the dark one, and shares
that one's file. What is about the computer rather than a setup is the same
in every file (SHARED_TABLES and SHARED_KEYS; settle_choices.py carries it).
"""

import json
import os
import re
import sys
import tomllib
from pathlib import Path

from paths import CONFIG_DIR
from themes import theme_available, theme_values
from toml_text import read_toml

# What every setup has in common: whole tables, and single keys of others.
# The computer, and the person's habits; what a desktop looks like, and what
# belongs to a time (a feature with `usual_from`), is each setup's own.
SHARED_TABLES = {
    "commands", "default_programs", "display", "extensions", "game_keys", "gestures", "idle", "input", "power",
    "session", "shortcuts", "theme_schedule",
}
SHARED_KEYS = {
    "app_grid": {"hidden", "order", "own_order"},
    "authentication": {"fingerprint_unlock"},
    "desktop_files": {"places", "order", "show"},
    "desktops": {"count", "drag_to_edge_ms", "swipe_fingers"},
    "dock": {
        "autohide", "badges", "click_minimizes", "groups", "icon_size", "largest_icon_size", "magnification",
        "minimize_into_app_icon",
    },
    "lock": {"fingerprint_unlock"},
    "notifications": {"banner_seconds"},
    "panel": {"clock_format", "hidden"},
    "sounds": {"enabled", "volume_feedback"},
    "window": {
        "borderless_full_screen", "drag_key", "quit_closes_app", "resize_reach", "snap_distance", "switcher_windows",
        "title_double_click",
    },
    "window_overview": {"show_group_icons"},
}
# Of the shared tables, what is a setup's own all the same: a feature.
OWN_KEYS = {
    "input": {"shake_to_find"},
}

# In a config's text, the word of [strings] called NAME.
STRING_PLACE = re.compile(r"\{string:([a-z_]+)\}")


def settings_home():
    """The folder that holds what the user has chosen about the desktop."""
    config_home = os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config")
    return Path(config_home) / "mavernix"


def default_desktop_path():
    """One line naming the desktop that starts by default."""
    return settings_home() / "desktop"


def read_config_file(config_path):
    """One desktop config file, as it is written (without its base)."""
    try:
        return read_toml(config_path)
    except OSError as error:
        sys.exit(f"user_choices: cannot read the desktop config {config_path}: {error.strerror}")
    except tomllib.TOMLDecodeError as error:
        sys.exit(f"user_choices: {config_path} is not valid TOML: {error}")


def user_config_dir():
    """Desktops the Theme Installer added, for this user only."""
    data_home = os.environ.get("XDG_DATA_HOME") or Path.home() / ".local" / "share"
    return Path(data_home) / "mavernix" / "config"


def find_desktop_config(name, beside=None):
    """The config file of the desktop called `name`, or None: next to
    `beside` if given, then the user's own, then the installed ones."""
    folders = [user_config_dir(), CONFIG_DIR]
    if beside is not None:
        folders.insert(0, Path(beside).parent)
    for folder in folders:
        candidate = folder / f"{name}.toml"
        if candidate.is_file():
            return candidate
    return None


def can_start(name):
    """Whether the desktop `name` has a config, and every config and theme it
    builds on is there. The shipped setups made from an imported look are
    not, until it is imported."""
    config_path = find_desktop_config(name)
    if config_path is None:
        return False
    try:
        theme = load_desktop_config(config_path).get("theme")
        return theme is not None and theme_available(theme)
    except SystemExit:
        return False


def desktop_names():
    """Every desktop that can start."""
    names = {path.stem for folder in (user_config_dir(), CONFIG_DIR) for path in folder.glob("*.toml")}
    return sorted(name for name in names if can_start(name))


def base_of(config_path, config):
    """The config file a config is based on, or None."""
    name = config.get("based_on")
    if name is None:
        return None
    base = find_desktop_config(name, beside=config_path)
    if base is None:
        sys.exit(f"user_choices: {config_path} is based on \"{name}\", but there is no desktop of that name")
    return base


def root_config_path(config_path):
    """The config at the bottom of a chain of based_on, the one with no base."""
    path = Path(config_path)
    seen = {path.resolve()}
    while True:
        base = base_of(path, read_config_file(path))
        if base is None:
            return path
        if base.resolve() in seen:
            sys.exit(f"user_choices: {config_path} is based on itself, through based_on")
        seen.add(base.resolve())
        path = base


def load_desktop_config(config_path):
    """A desktop config with what it is based on under it (see the top)."""
    # Exits on a looping chain, which would otherwise recurse forever.
    root_config_path(config_path)
    config = read_config_file(config_path)
    base = base_of(config_path, config)
    own_keys = {key: value for key, value in config.items() if key != "based_on"}
    if base is not None and "setup" not in config:
        own_keys.setdefault("appearance", "Dark")
    below = load_desktop_config(base) if base is not None else {}
    table = own_keys.get("setup")
    if isinstance(table, dict) and "behaves_as" in table:
        below = behaving_as(table["behaves_as"], laid_over(below, own_keys), below, config_path)
    return laid_over(below, own_keys)


def behaving_as(version, config, below, config_path):
    """`below`, the settings under a setup's own, as a Mac of that version
    had them ([setup] behaves_as). `config` is the two together."""
    # Here, because features.py needs this module.
    from features import VERSION, settings_as_in

    try:
        if not isinstance(version, str) or not VERSION.fullmatch(version):
            raise ValueError('`behaves_as` must be a version such as "10.6"')
        theme = theme_values(config["theme"])
    except (KeyError, ValueError) as error:
        print(f"user_choices: {config_path} behaves as its theme does: {error}", file=sys.stderr)
        return below
    return laid_over(below, settings_as_in(version, config, theme))


def setup_config_path(config_path):
    """The config of the setup that the one at `config_path` belongs to: the
    first with a [setup] table going down through based_on, itself included,
    else the one at the bottom."""
    # Exits on a looping chain.
    root_config_path(config_path)
    path = Path(config_path)
    while True:
        config = read_config_file(path)
        base = base_of(path, config)
        if "setup" in config or base is None:
            return path
        path = base


def setup_table(config_path):
    """The [setup] table of the setup a config belongs to, {} without one."""
    table = read_config_file(setup_config_path(config_path)).get("setup", {})
    return table if isinstance(table, dict) else {}


def choices_path(config_path):
    """Where the user's changes to the desktop config at `config_path` are kept."""
    return settings_home() / (setup_config_path(config_path).stem + ".json")


def held_choices_path(config_path):
    """The file to read those changes from: choices_path(), or, while a setup
    that kept them in another one's file before 0.9 has none yet, that one."""
    path = choices_path(config_path)
    origin = setup_table(config_path).get("first_choices")
    if origin and not path.exists():
        return settings_home() / f"{Path(origin).name}.json"
    return path


def borrowed_parts(config):
    """{part: theme} a desktop config borrows ([parts]). A dark desktop takes
    a part from the dark look of that theme, if it has one."""
    parts = config.get("parts")
    if not isinstance(parts, dict):
        return {}
    looks = {}
    appearance = config.get("appearance")
    if appearance is not None and any(parts.values()):
        for desktop in desktop_names():
            path = find_desktop_config(desktop)
            own, setup = read_config_file(path), setup_config_path(path)
            if path != setup and own.get("appearance", "Dark") == appearance and "theme" in own:
                looks.setdefault(read_config_file(setup).get("theme"), own["theme"])
    return {part: looks.get(theme, theme) for part, theme in parts.items()}


def is_shared(table, key):
    if table in SHARED_TABLES:
        return key not in OWN_KEYS.get(table, ())
    return key in SHARED_KEYS.get(table, ())


def split_choices(choices, shared):
    """The shared part of a setup's choices, or the rest."""
    part = {}
    for table, held in choices.items():
        if not isinstance(held, dict) or not held:
            if (table in SHARED_TABLES) == shared:
                part[table] = held
            continue
        kept = {key: value for key, value in held.items() if is_shared(table, key) == shared}
        if kept:
            part[table] = kept
    return part


def shared_part(choices):
    """What of a setup's choices holds in every setup."""
    return split_choices(choices, True)


def without_shared(choices):
    """What of a setup's choices is its own."""
    return split_choices(choices, False)


def with_strings(value, strings):
    """`value`, a config or a part of one, with every {string:NAME} in its
    texts replaced by that word of [strings]."""
    if isinstance(value, dict):
        return {key: with_strings(held, strings) for key, held in value.items()}
    if isinstance(value, list):
        return [with_strings(held, strings) for held in value]
    if isinstance(value, str) and "{string:" in value:
        return STRING_PLACE.sub(lambda place: str(strings.get(place.group(1), place.group(1))), value)
    return value


def laid_over(defaults, changes):
    """Returns `defaults` with `changes` laid over it.

    A table in both is joined key by key; anything else in `changes`, a list
    included, takes the place of what `defaults` had.
    """
    result = dict(defaults)
    for key, changed in changes.items():
        if isinstance(changed, dict) and isinstance(result.get(key), dict):
            result[key] = laid_over(result[key], changed)
        else:
            result[key] = changed
    return result


def with_user_choices(config, config_path):
    """Returns the desktop config with the user's changes, if any, laid over it.

    A damaged file is reported and skipped rather than stopping the desktop.
    """
    path = held_choices_path(config_path)
    if not path.is_file():
        return config
    try:
        with open(path) as file:
            changes = json.load(file)
        if not isinstance(changes, dict):
            raise ValueError("it does not hold a table")
    except (OSError, ValueError) as error:
        print(
            f"user_choices: leaving out {path}: {error}. "
            "The desktop starts with its defaults; delete or repair the file.",
            file=sys.stderr,
        )
        return config
    return laid_over(config, changes)
