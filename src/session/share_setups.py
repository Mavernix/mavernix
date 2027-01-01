"""A setup as a file for others: what goes into it, and what is taken from one.

Without pictures it is the text of a setup.toml; with the user's own icon
pictures it is a zip archive of that setup.toml and a folder icons/.

    format = 1
    title = "My Mix"
    description = "…"
    base = "sea-lion"               # the desktop its theme comes with
    base_title = "Sea Lion"
    behaves_as = "10.6"             # optional

    [settings.dock]                 # what differs from the base
    magnification = true

    [app_icons]                     # an icon's name, icons/FILE in the archive,
    "firefox" = "icons/1.png"       # or theme:NAME/FILE in an imported theme

    [app_names]
    "firefox" = "Internet"

The icons and names alone are such a file too, with `holds = "icons"` in
place of a base and settings; it goes with any theme.

A file comes from somebody else. So only settings listed here or belonging to
a feature are taken, each checked; many others of a desktop config name
programs to run. Everything is checked, and tried with the session's own
scripts, before the first file is written.
"""

import io
import os
import re
import subprocess
import sys
import tempfile
import tomllib
import zipfile
import zlib
from pathlib import Path, PurePosixPath

from features import VERSION, by_settings, load_features, unmet_need
from themes import PARTS, icon_theme_folders, theme_available, theme_directory, theme_values, user_themes_dir
from toml_text import toml_text
from user_choices import can_start, find_desktop_config, laid_over, load_desktop_config

FORMAT = 1
SETUP_FILE = "setup.toml"
LONGEST_TEXT = 60
LONGEST_DESCRIPTION = 300
LARGEST_SETUP = 1_000_000
LARGEST_PICTURE = 10_000_000
LARGEST_ARCHIVE = 200_000_000
MOST_PICTURES = 2000

# The settings a setup's file may hold besides the features' own, by table:
# "switch", "text", "texts" (a list), "picture" (one of a theme's), "theme" (its name), or the
# least and the greatest number.
# None that names a program, a file or something of this computer.
PORTABLE = {
    "app_grid": {"own_order": "switch", "search_field": "switch"},
    "blur": {
        "panel": "switch", "dock": "switch", "menu_bar": "switch", "dock_shelf": "switch",
        "overlays": "switch", "sidebars": "switch",
        "panel_opacity": (0, 1), "dock_opacity": (0, 1), "method": "text", "iterations": (0, 100),
        "degrade": (0, 100), "offset": (0, 100), "saturation": (0, 10), "alpha_threshold": (0, 1),
        "alpha_exponent": (0, 100),
    },
    "dashboard": {"backdrop": "text"},
    "desktop": {"picture": "picture"},
    "desktop_files": {"show": "switch"},
    "desktop_menus": {"name": "text"},
    "desktops": {"count": (1, 64), "full_screen_apart": "switch", "full_screen_edges": "switch"},
    "dock": {
        "icon_size": (16, 256), "largest_icon_size": (16, 256), "magnification": "switch", "autohide": "switch",
        "click_minimizes": "switch", "badges": "switch", "minimize_into_app_icon": "switch",
        "window_reflections": "switch", "window_reflection_blur": (0, 12), "window_reflection_opacity": (0, 1),
        "window_reflection_compression": (0, 10),
    },
    "fonts": {"family": "text", "rendering": "text"},
    "gtk": {"button_side": "text", "button_order": "texts", "use_theme": "switch"},
    "icons": {"programs": "text", "dock_and_menu_bar": "text"},
    "interface": {"scroll_bars": "text"},
    "notifications": {"banner_seconds": (0, 3600)},
    "parts": {part: "theme" for part in PARTS},
    "panel": {"translucent_menu_bar": "switch", "hidden": "texts"},
    "qt": {"use_theme": "switch"},
    "screenshot": {"flash": "switch"},
    "sounds": {"alert": "text", "pack": "text"},
    "window": {
        "animations": "switch", "minimize_effect": "text",
        "button_side": "text", "button_order": "texts", "title_double_click": "text", "maximize_button": "text",
        "snap_to_edges": "switch", "snap_distance": (0, 500), "snap_corner_distance": (0, 1000),
        "snap_keys": "switch", "resize_reach": (0, 100), "shared_edges": "switch", "quit_closes_app": "switch",
        "switcher_windows": "switch", "quick_open_close_ms": (0, 5000),
    },
    "window_overview": {"show_group_icons": "switch"},
}
# No line break: some of these end up in the compositor's settings file.
PLAIN_TEXT = re.compile(r"[\w .,+()'’&-]{0,80}")
APP_ID = re.compile(r"[\w.@+ -]{1,200}")
ICON_NAME = re.compile(r"[\w.@+ -]{1,200}")
ARCHIVE_PICTURE = re.compile(r"icons/[A-Za-z0-9_-][A-Za-z0-9._-]{0,120}")
PICTURE_KINDS = {".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp", ".ico", ".icns", ".svg", ".svgz", ".xpm",
                 ".tif", ".tiff"}


class Problem(Exception):
    """Something the user is told instead of the list."""


def one_line(text, longest=LONGEST_TEXT):
    """A text for people, from somebody else: one line, and no markup, which
    the windows it is shown in would follow."""
    if not isinstance(text, str):
        return ""
    return "".join(letter for letter in " ".join(text.split()) if letter.isprintable() and letter not in "<>")[:longest]


def counted(number, one, more):
    return one if number == 1 else more.format(number)


def is_plain_number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def fits(kind, value):
    if kind == "switch":
        return isinstance(value, bool)
    if kind == "text":
        return isinstance(value, str) and PLAIN_TEXT.fullmatch(value) is not None
    if kind == "texts":
        return isinstance(value, list) and len(value) <= 100 and all(fits("text", one) for one in value)
    if kind == "theme":
        return isinstance(value, str) and re.fullmatch(r"[A-Za-z0-9_-]{0,80}", value) is not None
    if kind == "picture":
        return isinstance(value, str) and not value.startswith("/") and ".." not in PurePosixPath(value).parts
    return is_plain_number(value) and kind[0] <= value <= kind[1]


def feature_values(features):
    """{(table, key): the values the features' variants set}"""
    values = {}
    for feature in features.values():
        for variant in feature["variants"].values():
            for table, keys in variant.get("set", {}).items():
                for key, value in keys.items():
                    values.setdefault((table, key), []).append(value)
    return values


def in_theme(path):
    """`path` as theme:NAME/FILE if it is a file of an imported theme, else ""."""
    themes = user_themes_dir()
    for folder, file in ((themes, Path(os.path.normpath(path))), (themes.resolve(), Path(path).resolve())):
        if file.is_relative_to(folder) and len(file.relative_to(folder).parts) > 1:
            return "theme:" + file.relative_to(folder).as_posix()
    return ""


def from_theme(choice):
    """The file theme:NAME/FILE means here, or None."""
    parts = PurePosixPath(choice.removeprefix("theme:")).parts
    if len(parts) < 2 or ".." in parts or parts[0] == "/":
        return None
    folder = theme_directory(parts[0])
    file = folder.joinpath(*parts[1:]) if folder is not None else None
    return file if file is not None and file.is_file() else None


def is_picture(name, data):
    """Whether the start of a file fits its name: a picture, nothing else."""
    kind = PurePosixPath(name).suffix.lower()
    beginnings = {
        ".png": [b"\x89PNG\r\n"], ".jpg": [b"\xff\xd8"], ".jpeg": [b"\xff\xd8"], ".gif": [b"GIF8"], ".bmp": [b"BM"],
        ".ico": [b"\0\0\1\0"], ".icns": [b"icns"], ".svgz": [b"\x1f\x8b"], ".tif": [b"II*\0", b"MM\0*"],
        ".tiff": [b"II*\0", b"MM\0*"],
    }
    if kind in beginnings:
        return data.startswith(tuple(beginnings[kind]))
    if kind == ".webp":
        return data[:4] == b"RIFF" and data[8:12] == b"WEBP"
    if kind == ".svg":
        return b"<svg" in data[:100_000]
    return kind == ".xpm" and b"XPM" in data[:200]


# --- Out -------------------------------------------------------------------------


def own_pictures(icons):
    """The user's own picture files among [app_icons]' choices, those of an
    imported theme left out."""
    return {app: choice for app, choice in icons.items()
            if isinstance(choice, str) and choice.startswith("/") and not in_theme(choice) and Path(choice).is_file()}


def write_shared(file, about, settings, icons, names, strings, with_pictures):
    """Writes the file; returns what did not go in, as sentences."""
    notes = []
    known = feature_values(load_features())
    kept = {}
    picture = settings.get("desktop", {}).get("picture", "")
    if isinstance(picture, str) and picture.startswith("/"):
        if in_theme(picture):
            settings = laid_over(settings, {"desktop": {"picture": in_theme(picture)}})
        else:
            notes.append("Your own desktop picture stays with you; the theme’s takes its place.")
    for table, keys in settings.items():
        for key, value in keys.items() if isinstance(keys, dict) else ():
            wanted = PORTABLE.get(table, {}).get(key)
            if table == "features" or (table, key) in known or (wanted is not None and fits(wanted, value)):
                kept.setdefault(table, {})[key] = value
    if strings:
        kept["strings"] = strings
    chosen, pictures, lost = gathered_icons(icons, with_pictures)
    write_file(file, "# A setup for Mavernix. Setups, Import… adds it.\n\n" + toml_text({
        "format": FORMAT, **about, "settings": kept, "app_icons": chosen, "app_names": usable_names(names)}), pictures)
    return notes + lost


def write_icons(file, title, icons, names, with_pictures):
    """Writes only the apps' icons and names; returns what did not go in."""
    chosen, pictures, notes = gathered_icons(icons, with_pictures)
    names = usable_names(names)
    if not chosen and not names:
        raise Problem("There is nothing to save without your own pictures.")
    write_file(file, "# App icons for Mavernix. Setups, Icons, Import… adds them.\n\n" + toml_text({
        "format": FORMAT, "holds": "icons", "title": title, "app_icons": chosen, "app_names": names}), pictures)
    return notes


def usable_names(names):
    return {app: name for app, name in names.items() if name and APP_ID.fullmatch(app)}


def gathered_icons(icons, with_pictures):
    """The icon choices as a file has them, the pictures by their contents
    ({data: name}), and what did not go in, as sentences."""
    notes = []
    chosen, pictures = {}, {}
    missing = left = 0
    mine = own_pictures(icons)
    for app, choice in sorted(icons.items()):
        if not isinstance(choice, str) or not choice or not APP_ID.fullmatch(app):
            continue
        if not choice.startswith("/"):
            chosen[app] = choice
        elif in_theme(choice):
            chosen[app] = in_theme(choice)
        elif app not in mine:
            missing += 1
        elif not with_pictures:
            left += 1
        else:
            kind = Path(choice).suffix.lower()
            data = b""
            if Path(choice).stat().st_size <= LARGEST_PICTURE:
                data = Path(choice).read_bytes()
            if not is_picture(choice, data):
                missing += 1
                continue
            # One picture for several programs goes in once.
            chosen[app] = pictures.setdefault(data, f"icons/{len(pictures) + 1}{kind}")
    if missing:
        notes.append(counted(missing, "One app icon was left out: its picture is gone, too large or cannot be read.",
                             "{} app icons were left out: their pictures are gone, too large or cannot be read."))
    if left:
        notes.append(counted(left, "One app icon of your own was left out.", "{} app icons of your own were left out."))
    if len(pictures) > MOST_PICTURES or sum(map(len, pictures)) > LARGEST_ARCHIVE:
        raise Problem("The app icons are too large for one file. Export without your own pictures.")
    return chosen, pictures, notes


def write_file(file, text, pictures):
    path = Path(file)
    fresh = path.with_name(f".{path.name}.{os.getpid()}.new")
    try:
        if pictures:
            with zipfile.ZipFile(fresh, "w", zipfile.ZIP_DEFLATED) as archive:
                archive.writestr(SETUP_FILE, text)
                for data, name in pictures.items():
                    archive.writestr(name, data)
        else:
            fresh.write_text(text)
        fresh.replace(path)
    except OSError as error:
        raise Problem(f"Could not write {path}: {error.strerror}.") from error
    finally:
        fresh.unlink(missing_ok=True)


# --- In --------------------------------------------------------------------------


def read_file(file, icons_only=False):
    """The setup.toml's tables, and the pictures by their names in the archive."""
    path = Path(file)
    not_one = f"{path.name} holds no app icons for Mavernix." if icons_only else f"{path.name} is not a setup for Mavernix."
    try:
        if not path.is_file():
            raise Problem(f"There is no file {path.name}.")
        size = path.stat().st_size
        pictures = {}
        if zipfile.is_zipfile(path):
            if size > LARGEST_ARCHIVE:
                raise Problem(f"{path.name} is too large for a setup.")
            with zipfile.ZipFile(path) as archive:
                entries = {entry.filename: entry for entry in archive.infolist()}
                if SETUP_FILE not in entries:
                    raise Problem(not_one)
                text = read_entry(archive, entries[SETUP_FILE], LARGEST_SETUP)
                wanted = [name for name in entries if ARCHIVE_PICTURE.fullmatch(name)]
                if len(wanted) > MOST_PICTURES:
                    raise Problem(f"{path.name} holds too many pictures.")
                total = 0
                for name in wanted:
                    pictures[name] = read_entry(archive, entries[name], LARGEST_PICTURE)
                    total += len(pictures[name])
                    if total > LARGEST_ARCHIVE:
                        raise Problem(f"{path.name} is too large for a setup.")
        else:
            if size > LARGEST_SETUP:
                raise Problem(not_one)
            text = path.read_bytes()
        held = tomllib.load(io.BytesIO(text))
    except OSError as error:
        raise Problem(f"Could not read {path.name}: {error.strerror or error}.") from error
    except (ValueError, RecursionError) as error:
        raise Problem(not_one) from error
    except (zipfile.BadZipFile, zlib.error, RuntimeError, NotImplementedError, EOFError) as error:
        # A broken archive, one with a password, or packed in another way.
        raise Problem(f"{path.name} is damaged or cannot be unpacked.") from error
    number = held.get("format")
    only_icons = held.get("holds") == "icons"
    if not isinstance(number, int) or isinstance(number, bool) or not (only_icons or isinstance(held.get("base"), str)):
        raise Problem(not_one)
    if number > FORMAT:
        raise Problem("This file was made with a newer Mavernix. Update Mavernix, then try again.")
    if only_icons and not icons_only:
        raise Problem(f"{path.name} holds only app icons. Add it to a setup: Customize…, Icons, Import…")
    return held, pictures


def read_entry(archive, entry, largest):
    # Only as `export` and every common program pack; others fail in ways of their own.
    if entry.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED):
        raise NotImplementedError(f"compression method {entry.compress_type}")
    # The size it claims may be wrong, so no more than that is ever unpacked.
    with archive.open(entry) as file:
        data = file.read(largest + 1)
    if len(data) > largest:
        raise Problem(f"{PurePosixPath(entry.filename).name} in the archive is too large.")
    return data


def table_of(held, name):
    table = held.get(name, {})
    return table if isinstance(table, dict) else {}


def installed_apps():
    """The IDs of every installed program."""
    data_home = os.environ.get("XDG_DATA_HOME") or str(Path.home() / ".local" / "share")
    data_dirs = (os.environ.get("XDG_DATA_DIRS") or "/usr/local/share:/usr/share").split(":")
    found = set()
    for folder in [data_home, *data_dirs]:
        applications = Path(folder) / "applications"
        if folder and applications.is_dir():
            # A folder inside is part of the ID (kde/okular.desktop is kde-okular).
            found.update("-".join(file.relative_to(applications).with_suffix("").parts)
                         for file in applications.rglob("*.desktop"))
    return found


def read_shared(file, known_strings):
    """What a file would add here, everything in it checked:

    { title, description, base, base_title, behaves_as, settings, app_icons,
      app_names, pictures, notes }

    `notes` says in sentences what is not there and what happens instead.
    Raises Problem if it cannot be added at all."""
    held, archived = read_file(file)
    notes = []

    # The theme before anything else: without it there is nothing to add to.
    base = held["base"]
    base_title = one_line(held.get("base_title")) or one_line(base)
    if not re.fullmatch(r"[A-Za-z0-9_-]+", base) or not can_start(base):
        raise Problem(f"This setup needs the theme “{base_title}”, which is not installed. "
                      "Import it with the Theme Installer first, then try again. Nothing was changed.")
    below = load_desktop_config(find_desktop_config(base))
    try:
        theme = theme_values(below["theme"])
    except (OSError, ValueError, SystemExit) as error:
        raise Problem(f"The theme “{base_title}” cannot be read. Import it again first.") from error

    behaves_as = held.get("behaves_as", "")
    if behaves_as and not (isinstance(behaves_as, str) and VERSION.fullmatch(behaves_as)):
        behaves_as = ""

    features = load_features()
    settings, unknown = known_settings(table_of(held, "settings"), features, known_strings)
    notes += missing_variants(settings, features, theme, below)
    if unknown:
        notes.append(counted(unknown, "One setting is not known here and is left out.",
                             "{} settings are not known here and are left out."))
    notes += missing_parts(settings, theme, below)

    icons, names, pictures, lost = icons_and_names(held, archived)
    notes += lost

    return {
        "title": one_line(held.get("title")) or "Imported Setup",
        "description": one_line(held.get("description"), LONGEST_DESCRIPTION),
        "base": base, "base_title": base_title, "behaves_as": behaves_as, "settings": settings,
        "app_icons": icons, "app_names": names, "pictures": pictures, "notes": notes,
    }


def read_icons(file):
    """The icons and names in a file, a setup's or one of icons alone:
    { app_icons, app_names, pictures, notes }"""
    icons, names, pictures, notes = icons_and_names(*read_file(file, icons_only=True))
    if not icons and not names:
        raise Problem(f"{Path(file).name} holds no app icons that can be used here.")
    return {"app_icons": icons, "app_names": names, "pictures": pictures, "notes": notes}


def icons_and_names(held, archived):
    """The usable icons and names, the pictures, and what is missing."""
    notes = []
    icons, pictures, lost = known_icons(table_of(held, "app_icons"), archived)
    names = {app: one_line(name) for app, name in table_of(held, "app_names").items()
             if APP_ID.fullmatch(app) and one_line(name)}
    if lost:
        notes.append(counted(lost, "One app icon cannot be used; the app keeps its own.",
                             "{} app icons cannot be used; those apps keep their own."))
    apps = installed_apps()
    absent = sorted(app for app in {*icons, *names} if app not in apps)
    if absent:
        some = ", ".join(absent[:4]) + (" and more" if len(absent) > 4 else "")
        notes.append(f"Not installed: {some}. Their icons and names show once they are.")
    return icons, names, pictures, notes


def known_settings(tables, features, known_strings):
    """The settings that may be taken, and how many others there were."""
    from_features = feature_values(features)
    settings = {}
    unknown = 0
    for table, keys in tables.items():
        if not isinstance(keys, dict):
            unknown += 1
            continue
        for key, value in keys.items():
            if table == "features":
                # missing_variants() looks at the names.
                good = isinstance(value, str)
            elif table == "strings":
                value = one_line(value)
                good = key in known_strings and value != ""
            else:
                kind = PORTABLE.get(table, {}).get(key)
                # 1 is not True here, as it is to Python.
                good = any(type(one) is type(value) and one == value for one in from_features.get((table, key), [])) \
                    or (kind is not None and fits(kind, value))
            if good:
                settings.setdefault(table, {})[key] = value
            else:
                unknown += 1
    return settings, unknown


def missing_variants(settings, features, theme, below):
    """Takes out of `settings` what is not to be had here; says so."""
    notes = []
    for name, variant in list(settings.get("features", {}).items()):
        feature = features.get(name)
        if feature is None or by_settings(feature) or variant not in feature["variants"]:
            title = one_line(name.replace("_", " ")).title() if feature is None else feature["title"]
            notes.append(f"{title}: “{one_line(variant)}” is not available here; the usual one is used.")
            del settings["features"][name]
    config = laid_over(below, settings)
    for name, variant in list(settings.get("features", {}).items()):
        reason = unmet_need(features[name]["variants"][variant], theme, config, features)
        if reason:
            notes.append(f"{features[name]['title']}: {reason}")
            del settings["features"][name]
    if not settings.get("features", True):
        del settings["features"]
    return notes


def missing_parts(settings, theme, below):
    """The same for icon themes, a sound pack and a desktop picture."""
    notes = []
    theme_dir = theme_directory(below["theme"])
    folders = icon_theme_folders(theme_dir)
    gone = set()
    for key, name in list(settings.get("icons", {}).items()):
        if name and not any((folder / name / "index.theme").is_file() for folder in folders):
            gone.add(name)
            del settings["icons"][key]
    for name in sorted(gone):
        notes.append(f"The icon theme “{name}” is not installed; the theme’s own icons are used.")
    for part, name in list(settings.get("parts", {}).items()):
        if name and not theme_available(name):
            del settings["parts"][part]
            notes.append(f"{part.replace('_', ' ').capitalize()} are borrowed from the theme “{name}”, which is not installed; "
                         "the theme’s own are used.")
    pack = settings.get("sounds", {}).get("pack")
    if pack and not any((folder.parent / "sounds" / pack).is_dir() for folder in folders):
        settings["sounds"].pop("alert", None)
        del settings["sounds"]["pack"]
        notes.append(f"The sound pack “{pack}” is not installed; the theme’s own sounds are used.")
    picture = settings.get("desktop", {}).get("picture")
    if picture and picture.startswith("theme:") and from_theme(picture) is not None:
        settings["desktop"]["picture"] = str(from_theme(picture))
    elif picture and not (theme_dir / picture).is_file():
        del settings["desktop"]["picture"]
        notes.append("The desktop picture is not there; the theme’s own is used.")
    return notes


def known_icons(choices, archived):
    """The usable choices, the pictures they need, and how many were lost."""
    icons, pictures = {}, {}
    lost = 0
    for app, choice in choices.items():
        if not APP_ID.fullmatch(app) or not isinstance(choice, str):
            lost += 1
        elif choice.startswith("theme:"):
            file = from_theme(choice)
            if file is None:
                lost += 1
            else:
                icons[app] = str(file)
        elif choice.startswith("icons/"):
            data = archived.get(choice)
            if data is None or not is_picture(choice, data):
                lost += 1
            else:
                icons[app] = choice
                pictures[choice] = data
        elif ICON_NAME.fullmatch(choice):
            icons[app] = choice
        else:
            lost += 1
    return icons, pictures, lost


def try_out(configs):
    """Has the session's scripts read the configs ({name: tables}) in a folder
    of their own: what would keep the desktop from starting shows here."""
    session = Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory(prefix="mavernix-setup-") as folder:
        for name, config in configs.items():
            (Path(folder) / f"{name}.toml").write_text(toml_text(config))
        for name in configs:
            for script, ending in (("make_shell_config.py", "json"), ("make_wayfire_config.py", "ini")):
                try:
                    result = subprocess.run(
                        [sys.executable, str(session / script), f"{folder}/{name}.toml", f"{folder}/out/{name}.{ending}"],
                        capture_output=True, text=True, timeout=60, check=False)
                except subprocess.TimeoutExpired as error:
                    raise Problem("This setup could not be tried out. Nothing was changed.") from error
                if result.returncode != 0:
                    print(result.stderr, file=sys.stderr)
                    reason = one_line((result.stderr.strip().splitlines() or [""])[-1], 200)
                    raise Problem(f"This setup would not start here, so nothing was changed. ({reason})")
