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
"""

import json
import os
import shutil
import sys
from pathlib import Path

from user_choices import choices_path, settings_home, setup_table, shared_part, without_shared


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


def settle(config_path):
    own_path = choices_path(config_path)
    state = read_table(state_path()) or {}
    known = state.get("known") if isinstance(state.get("known"), list) else []
    first = own_path.stem not in known

    # Setups that kept their choices together before each had a file: what
    # was chosen then goes on holding in each.
    origin = setup_table(config_path).get("first_choices")
    if first and origin and not own_path.exists():
        origin_path = settings_home() / f"{Path(origin).name}.json"
        if origin_path.is_file():
            shutil.copyfile(origin_path, own_path)

    last = state.get("last")
    if isinstance(last, str) and last != own_path.stem:
        source = read_table(settings_home() / f"{Path(last).name}.json")
        own = read_table(own_path)
        if source is None or own is None:
            print(f"settle_choices: {own_path} or the file used last ({last}.json) is damaged; "
                  "the shared settings are not carried over", file=sys.stderr)
        else:
            if first and own:
                shutil.copyfile(own_path, own_path.with_name(own_path.name + ".before-setups"))
            settled = joined(own if first else without_shared(own), shared_part(source))
            if settled != own:
                write_table(own_path, settled)

    write_table(state_path(), {"last": own_path.stem, "known": sorted({*known, own_path.stem})})


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: settle_choices.py CONFIG.toml")
    settle(Path(sys.argv[1]))
