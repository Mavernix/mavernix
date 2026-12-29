"""Gets a setup's choices file ready before the setup runs.

    python settle_choices.py CONFIG.toml

Each setup keeps what the user changed in a file of its own
(user_choices.py), but some of it is about the computer or the person and
not about a setup: the keyboard, the screens, the programs in the Dock. That
part (SHARED_TABLES, SHARED_KEYS) is carried over from the setup used last,
at login and at every switch, so it stays the same everywhere.

~/.config/mavernix/.setups.json remembers which file was used last and which
have had the shared part before. A file that has not is only added to, and
kept first as NAME.json.before-setups: it is from a version in which it was
on its own.

The programs' icons and names were shared once and are each setup's own now:
the first time, every setup gets those of the one used last (`own_icons`).
The other way round, habits such as the Dock's magnification were each
setup's own once: the first time, those chosen in any setup are gathered, the
one used last deciding (`shared_habits`).
"""

import json
import os
import shutil
import sys
from pathlib import Path

from user_choices import (SHARED_KEYS, choices_path, desktop_names, find_desktop_config, held_choices_path,
                          settings_home, shared_part, without_shared)

ICON_TABLES = ("app_icons", "app_names")
# Shared since 0.9; before, each setup had its own.
HABITS = {
    "app_grid": {"own_order"},
    "desktop_files": {"show"},
    "desktops": {"count", "drag_to_edge_ms"},
    "dock": SHARED_KEYS["dock"] - {"groups"},
    "notifications": SHARED_KEYS["notifications"],
    "panel": {"hidden"},
    "window": SHARED_KEYS["window"],
    "window_overview": SHARED_KEYS["window_overview"],
}


def state_path():
    return settings_home() / ".setups.json"


def read_table(path):
    """The JSON table at `path`: {} if there is no file, None if damaged."""
    try:
        held = json.loads(path.read_text())
    except FileNotFoundError:
        return {}
    except (OSError, ValueError):
        return None
    return held if isinstance(held, dict) else None


def write_table(path, table):
    # So that a reader never finds half a file.
    path.parent.mkdir(parents=True, exist_ok=True)
    fresh = path.with_name(f".{path.name}.{os.getpid()}.new")
    fresh.write_text(json.dumps(table, indent=1, ensure_ascii=False) + "\n")
    fresh.replace(path)


def joined(below, above):
    """Two choices tables as one, `above`'s values first."""
    result = {table: dict(held) if isinstance(held, dict) else held for table, held in below.items()}
    for table, held in above.items():
        if isinstance(held, dict) and isinstance(result.get(table), dict):
            result[table].update(held)
        else:
            result[table] = held
    return result


def hand_out_icons(source_path, known):
    """Gives every setup the icons and names in the choices file at
    `source_path`, which held for all of them until now."""
    source = read_table(source_path) or {}
    icons = {table: source[table] for table in ICON_TABLES if source.get(table)}
    paths = {choices_path(find_desktop_config(name)): find_desktop_config(name) for name in desktop_names()}
    for path, config_path in paths.items():
        # One that reads an older setup's file until it is first used finds them there.
        if path == source_path or (held_choices_path(config_path) != path and held_choices_path(config_path).is_file()):
            continue
        own = read_table(path)
        if own is None:
            continue
        if path.stem in known:
            # Carried over when it was last used, so maybe an older state of them.
            given = {**{table: held for table, held in own.items() if table not in ICON_TABLES}, **icons}
        else:
            given = joined(icons, own)
        if given != own:
            write_table(path, given)


def gather_habits(last_path, known):
    """Adds to the choices file at `last_path` what is shared and was chosen
    only in other setups, while each still kept that to itself."""
    held = read_table(last_path)
    if held is None:
        return
    others = [settings_home() / f"{Path(name).name}.json" for name in known if isinstance(name, str)]
    others = [path for path in others if path != last_path and path.is_file()]
    gathered = {}
    # The one changed last over the older ones.
    for path in sorted(others, key=lambda path: path.stat().st_mtime):
        shared = shared_part(read_table(path) or {})
        # Whole shared tables went along before; what is missing there was taken back.
        gathered = joined(gathered, {table: {key: value for key, value in keys.items() if key in HABITS[table]}
                                     for table, keys in shared.items() if table in HABITS and isinstance(keys, dict)})
    gathered = joined({table: keys for table, keys in gathered.items() if keys}, held)
    if gathered != held:
        write_table(last_path, gathered)


def settle(config_path):
    own_path = choices_path(config_path)
    state = read_table(state_path()) or {}
    known = state.get("known") if isinstance(state.get("known"), list) else []
    first = own_path.stem not in known

    # Setups that kept their choices together before each had a file: what
    # was chosen then goes on holding in each.
    held_path = held_choices_path(config_path)
    if held_path != own_path and held_path.is_file():
        shutil.copyfile(held_path, own_path)

    last = state.get("last")
    if isinstance(last, str) and not state.get("shared_habits"):
        gather_habits(settings_home() / f"{Path(last).name}.json", known)
    if isinstance(last, str) and last != own_path.stem:
        source = read_table(settings_home() / f"{Path(last).name}.json")
        own = read_table(own_path)
        if source is None or own is None:
            print(f"settle_choices: {own_path} or the file used last ({last}.json) is damaged; "
                  "the shared settings are not carried over", file=sys.stderr)
        else:
            if first and any(table not in ICON_TABLES for table in own):
                shutil.copyfile(own_path, own_path.with_name(own_path.name + ".before-setups"))
            settled = joined(own if first else without_shared(own), shared_part(source))
            if settled != own:
                write_table(own_path, settled)

    if not state.get("own_icons"):
        used_last = settings_home() / f"{Path(last).name}.json" if isinstance(last, str) else own_path
        hand_out_icons(used_last, known)

    write_table(state_path(), {"last": own_path.stem, "known": sorted({*known, own_path.stem}), "own_icons": True,
                               "shared_habits": True})


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: settle_choices.py CONFIG.toml")
    settle(Path(sys.argv[1]))
