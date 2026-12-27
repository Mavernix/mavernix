#!/usr/bin/env python3
"""Hands the running compositor what changed in its settings file.

    tell_compositor.py BEFORE.ini NOW.ini

Wayfire reloads the file by itself, but only if it got a file watcher when it
started. Linux gives each user 128 of those by default, and browsers and
editors can use up all of them. Such a session kept its window frames, keys
and snapping as they were at login, whatever the user picked. So the changes
also go over Wayfire's control socket; getting them twice does no harm.
"""

import configparser
import sys

from compositor_call import call

# Set up once, at login, or by their own protocol (screens, input devices).
LEFT_ALONE = ("autostart", "output:", "input-device:", "core.plugins")
# The settings file spreads these lists over pairs of keys: PREFIX_NAME, the
# key, and command_NAME, what it runs.
COMMAND_LISTS = {
    "bindings": "binding_", "repeatable_bindings": "repeatable_binding_",
    "always_bindings": "always_binding_", "release_bindings": "release_binding_",
}


def read_settings(path):
    """{section: {key: text}}"""
    parser = configparser.RawConfigParser(delimiters=("=",), comment_prefixes=("#",), strict=False)
    parser.optionxform = str
    with open(path) as file:
        parser.read_file(file)
    return {section: dict(parser[section]) for section in parser.sections()}


def command_lists(section):
    """The [command] section as the lists Wayfire keeps, each entry by name."""
    return {f"command/{name}": {key.removeprefix(prefix): {"command": section.get("command_" + key.removeprefix(prefix), ""),
                                                           "binding": keys}
                                for key, keys in section.items() if key.startswith(prefix)}
            for name, prefix in COMMAND_LISTS.items()}


def changes(before, now):
    """{"section/key": the new value, or None for the compositor's default}"""
    found = {}
    for section in {**before, **now}:
        old, new = before.get(section, {}), now.get(section, {})
        if section == "command":
            old_lists, new_lists = command_lists(old), command_lists(new)
            found.update({name: held for name, held in new_lists.items() if held != old_lists[name]})
            continue
        for key in {**old, **new}:
            if old.get(key) != new.get(key) and not f"{section}.{key}".startswith(LEFT_ALONE):
                found[f"{section}/{key}"] = new.get(key)
    return found


def tell(found, ask=call):
    """Sets every option the compositor knows, all in one go."""
    wanted = {}
    for name, value in found.items():
        # One name it does not know would make it refuse them all.
        known = ask("wayfire/get-config-option", {"option": name})
        if "error" not in known:
            wanted[name] = known["default"] if value is None else value
    if wanted and "error" in ask("wayfire/set-config-options", wanted):
        # It stops at one it refuses; the others still count.
        for name, value in wanted.items():
            answer = ask("wayfire/set-config-options", {name: value})
            if "error" in answer:
                print(f"tell_compositor: the compositor refused {answer['error']}", file=sys.stderr)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: tell_compositor.py BEFORE.ini NOW.ini")
    try:
        tell(changes(read_settings(sys.argv[1]), read_settings(sys.argv[2])))
    except (OSError, ValueError, configparser.Error) as error:
        sys.exit(f"tell_compositor: could not hand over the new settings: {error}")
