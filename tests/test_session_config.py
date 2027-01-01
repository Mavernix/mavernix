"""The session's decisions at login (src/session): for each shipped desktop
config, the compositor's settings and the shell's are written without error and
name the right theme; the desktop that starts when none is named is the right
one; and themes are held to the format and may build on one another.

Run by `meson test`, which says where the sources are (tests/meson.build).
"""

import configparser
import contextlib
import fnmatch
import importlib.machinery
import importlib.util
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import textwrap
import tomllib
import unittest
import unittest.mock
import zipfile
from pathlib import Path

SESSION_SOURCE_DIR = Path(os.environ["SESSION_SOURCE_DIR"])
CONFIG_DIR = Path(os.environ["CONFIG_SOURCE_DIR"])
THEMES_DIR = Path(os.environ["THEMES_SOURCE_DIR"])
THEME_DOCS_DIR = Path(os.environ["THEME_DOCS_DIR"])
LOOKS_DIR = Path(os.environ["LOOKS_SOURCE_DIR"])
SHELL_SOURCE_DIR = Path(os.environ["SHELL_SOURCE_DIR"])

# The desktops whose themes are shipped.
DESKTOPS = ["plain"]


class SessionTestCase(unittest.TestCase):
    """Runs the session's scripts as if the desktop were installed, from the
    sources: a paths module of its own points at the shipped configs and
    themes, and a home of its own keeps the user's files out of it."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        folder = Path(self.folder.name)
        # Run from inside a desktop session, the scripts would ask its compositor about its screens.
        without_compositor = unittest.mock.patch.dict(os.environ)
        without_compositor.start()
        self.addCleanup(without_compositor.stop)
        os.environ.pop("WAYFIRE_SOCKET", None)

        # The installed data folder, made of the sources' configs and themes.
        data = folder / "share" / "mavernix"
        data.mkdir(parents=True)
        (data / "config").symlink_to(CONFIG_DIR)
        (data / "themes").symlink_to(THEMES_DIR)
        (data / "shell").symlink_to(SHELL_SOURCE_DIR)
        subprocess.run([sys.executable, str(SESSION_SOURCE_DIR / "check_theme.py"), "--collect",
                        str(THEME_DOCS_DIR), str(data / "theme-keys.json")], check=True)
        paths = (SESSION_SOURCE_DIR / "paths.py.in").read_text()
        paths = paths.replace("@LIBRARY_DIR@", str(folder / "lib" / "mavernix"))
        paths = paths.replace("@DATA_DIR@", str(data))
        (folder / "paths.py").write_text(paths)

        self.home = folder / "home"
        self.environment = {
            **os.environ,
            "HOME": str(self.home),
            "XDG_CONFIG_HOME": str(self.home / ".config"),
            "XDG_DATA_HOME": str(self.home / ".local" / "share"),
            "PYTHONPATH": str(folder),
        }

    def tearDown(self):
        self.folder.cleanup()

    def run_script(self, script, *arguments, may_fail=False):
        result = subprocess.run([sys.executable, str(SESSION_SOURCE_DIR / script), *map(str, arguments)],
                                env=self.environment, capture_output=True, text=True)
        if may_fail:
            return result
        self.assertEqual(result.returncode, 0, f"{script} failed:\n{result.stderr}")
        return result.stdout

    def user_theme(self, name, text):
        """A theme of the user's own, with theme.toml holding `text`."""
        folder = self.home / ".local" / "share" / "mavernix" / "themes" / name
        folder.mkdir(parents=True)
        (folder / "theme.toml").write_text(text)
        return folder


class TestWrittenSettings(SessionTestCase):
    def test_compositor_settings(self):
        for desktop in DESKTOPS:
            with self.subTest(desktop=desktop):
                written = self.home / f"{desktop}.ini"
                self.run_script("make_wayfire_config.py", CONFIG_DIR / f"{desktop}.toml", written)
                settings = configparser.ConfigParser(interpolation=None, strict=False)
                settings.read(written)
                self.assertIn("themed-decoration", settings["core"]["plugins"].split())
                self.assertEqual(Path(settings["themed-decoration"]["theme"]).name, desktop)

    def test_the_users_own_wayfire_settings_come_last(self):
        own = self.home / ".config" / "mavernix" / "wayfire.ini"
        own.parent.mkdir(parents=True)
        own.write_text("[workarounds]\ndisable_primary_selection = true\n")
        written = self.home / "plain.ini"
        self.run_script("make_wayfire_config.py", CONFIG_DIR / "plain.toml", written)
        text = written.read_text()
        self.assertIn("disable_primary_selection = false", text)
        self.assertTrue(text.rstrip().endswith("disable_primary_selection = true"))

    def test_the_users_own_plugins_are_added_to_the_list(self):
        own = self.home / ".config" / "mavernix" / "wayfire.ini"
        own.parent.mkdir(parents=True)
        own.write_text("[core]\nplugins = oswitch move\n\n[oswitch]\nnext_output_with_win = <shift> <super> KEY_RIGHT\n")
        written = self.home / "plain.ini"
        self.run_script("make_wayfire_config.py", CONFIG_DIR / "plain.toml", written)
        settings = configparser.ConfigParser(interpolation=None, strict=False)
        settings.read(written)
        plugins = settings["core"]["plugins"].split()
        self.assertIn("themed-decoration", plugins)
        self.assertIn("oswitch", plugins)
        self.assertEqual(plugins.count("move"), 1)
        self.assertEqual(written.read_text().count("plugins ="), 1)
        self.assertEqual(settings["oswitch"]["next_output_with_win"], "<shift> <super> KEY_RIGHT")

    def test_closed_programs_are_noted_unless_switched_off(self):
        for note in (True, False):
            with self.subTest(note=note):
                text = (CONFIG_DIR / "plain.toml").read_text()
                self.home.mkdir(parents=True, exist_ok=True)
                desktop = self.home / "plain.toml"
                desktop.write_text(text.replace("note_closed_programs = true",
                                                f"note_closed_programs = {str(note).lower()}"))
                written = self.home / "plain.ini"
                self.run_script("make_wayfire_config.py", desktop, written)
                settings = configparser.ConfigParser(interpolation=None, strict=False)
                settings.read(written)
                self.assertEqual("closed-programs" in settings["core"]["plugins"].split(), note)

    def test_shell_settings(self):
        for desktop in DESKTOPS:
            with self.subTest(desktop=desktop):
                written = self.home / f"{desktop}.json"
                self.run_script("make_shell_config.py", CONFIG_DIR / f"{desktop}.toml", written)
                settings = json.loads(written.read_text())
                self.assertEqual(settings["desktop"], desktop)
                self.assertEqual(Path(settings["theme_directory"]).name, desktop)
                self.assertIn("window", settings["theme"])

    def test_a_half_installed_extension_is_not_taken_for_one(self):
        folder = self.home / ".config" / "mavernix" / "extensions"
        for name in ("echo", ".echo-old"):
            (folder / name).mkdir(parents=True)
            (folder / name / "extension.toml").write_text('title = "Echo"\n')
        written = self.home / "plain.json"
        self.run_script("make_shell_config.py", CONFIG_DIR / "plain.toml", written)
        self.assertEqual(list(json.loads(written.read_text())["extensions"]), ["echo"])


class TestRefreshedExtensions(SessionTestCase):
    """An extension installed while the desktop runs (refresh_extensions.py)."""

    def setUp(self):
        super().setUp()
        self.settings_file = self.home / "state" / "shell.json"
        self.run_script("make_shell_config.py", CONFIG_DIR / "plain.toml", self.settings_file)
        self.settings = json.loads(self.settings_file.read_text())

        # A shell of its own, which notes what it is asked and whether the
        # list was written by then.
        shell_bin = Path(self.folder.name) / "bin"
        shell_bin.mkdir()
        self.asked_shell = Path(self.folder.name) / "asked-shell"
        shell = shell_bin / "qs"
        shell.write_text(f"""#!/bin/sh
listed=no; [ -f {self.settings["extensions_file"]} ] && listed=yes
echo "$* (list written: $listed)" >> {self.asked_shell}
""")
        shell.chmod(0o755)
        self.environment["PATH"] = f"{shell_bin}:{self.environment['PATH']}"

    def add_extension(self, name):
        folder = self.home / ".config" / "mavernix" / "extensions" / name
        folder.mkdir(parents=True)
        (folder / "extension.toml").write_text(f'title = "{name}"\n')

    def found(self):
        return list(json.loads(Path(self.settings["extensions_file"]).read_text())["extensions"])

    def asked(self):
        """What the shell was asked, one line for each time, without the shell's folder."""
        if not self.asked_shell.exists():
            return []
        return [line.split(" ipc ", 1)[1] for line in self.asked_shell.read_text().splitlines()]

    def test_the_list_beside_the_settings_follows_the_folder(self):
        self.assertEqual(Path(self.settings["extensions_file"]), self.settings_file.with_name("extensions.json"))
        self.run_script("refresh_extensions.py", self.settings_file)
        self.assertEqual(self.found(), [])
        self.add_extension("echo")
        self.run_script("refresh_extensions.py", self.settings_file)
        self.assertEqual(self.found(), ["echo"])
        self.assertEqual(self.asked(), [])

    def test_an_update_is_loaded_through_a_new_link(self):
        # The shell keeps code by its path; an update must come by a new one.
        def load_directory():
            self.run_script("refresh_extensions.py", self.settings_file)
            found = json.loads(Path(self.settings["extensions_file"]).read_text())["extensions"]
            return Path(found["echo"]["load_directory"])

        self.add_extension("echo")
        folder = self.home / ".config" / "mavernix" / "extensions" / "echo"
        first = load_directory()
        self.assertEqual(first.resolve(), folder.resolve())
        self.assertEqual(load_directory(), first)

        # As the App Store updates it: a new folder swapped in.
        staged = folder.with_name(".echo-new")
        staged.mkdir()
        (staged / "extension.toml").write_text('title = "echo"\nversion = "2"\n')
        shutil.rmtree(folder)
        staged.rename(folder)
        second = load_directory()
        self.assertNotEqual(second, first)
        self.assertEqual(second.resolve(), folder.resolve())

        # As someone working on it: a file changed in place.
        manifest = folder / "extension.toml"
        manifest.write_text(manifest.read_text() + 'description = "longer"\n')
        os.utime(manifest, ns=(1, manifest.stat().st_mtime_ns + 1))
        self.assertNotIn(load_directory(), (first, second))

    def test_enable_asks_the_shell_once_the_list_is_written(self):
        self.add_extension("echo")
        self.run_script("refresh_extensions.py", self.settings_file, "--enable", "echo")
        self.assertEqual(self.asked(), ["call extensions switchOn echo (list written: yes)"])

    def test_the_users_choices_are_left_to_the_shell(self):
        self.add_extension("echo")
        self.run_script("refresh_extensions.py", self.settings_file, "--enable", "echo")
        self.assertFalse(Path(self.settings["user_choices_file"]).exists())

    def test_a_name_not_found_still_writes_the_list(self):
        self.add_extension("echo")
        result = self.run_script("refresh_extensions.py", self.settings_file, "--enable", "nothing", may_fail=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("no extension called nothing", result.stderr)
        self.assertEqual(self.found(), ["echo"])
        self.assertEqual(self.asked(), [])

    def test_a_shell_that_fails_is_reported(self):
        (Path(self.folder.name) / "bin" / "qs").write_text("#!/bin/sh\necho 'no shell running' >&2\nexit 1\n")
        self.add_extension("echo")
        result = self.run_script("refresh_extensions.py", self.settings_file, "--enable", "echo", may_fail=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("no shell running", result.stderr)
        self.assertEqual(self.found(), ["echo"])


class TestPickedDesktop(SessionTestCase):
    def picked(self):
        return self.run_script("pick_desktop.py").strip()

    def choose(self, name):
        chosen = self.home / ".config" / "mavernix" / "desktop"
        chosen.parent.mkdir(parents=True, exist_ok=True)
        chosen.write_text(name + "\n")

    def import_sea_lion(self):
        """What the Theme Installer leaves: Sea Lion's themes and its desktops.
        Any theme will do as the imported one; the plain theme is at hand."""
        data = self.home / ".local" / "share" / "mavernix"
        for theme in ("sea-lion-dark", "sea-lion"):
            shutil.copytree(THEMES_DIR / "plain", data / "themes" / theme)
        (data / "config").mkdir(parents=True)
        for desktop in ("sea-lion-dark", "sea-lion"):
            shutil.copyfile(LOOKS_DIR / "sea-lion" / f"{desktop}.toml", data / "config" / f"{desktop}.toml")

    def test_plain_before_anything_is_imported(self):
        self.assertEqual(self.picked(), "plain")

    def test_sea_lion_once_its_theme_is_imported(self):
        self.import_sea_lion()
        self.assertEqual(self.picked(), "sea-lion")

    def test_the_users_choice_comes_first(self):
        self.import_sea_lion()
        self.choose("plain")
        self.assertEqual(self.picked(), "plain")

    def test_the_schedule_picks_by_the_time_of_login(self):
        self.import_sea_lion()
        self.choose("sea-lion")
        choices = self.home / ".config" / "mavernix" / "plain.json"
        choices.write_text(json.dumps({"theme_schedule": TestThemeSchedule.SCHEDULE}))

        def at(hour):
            asked = ("import datetime, sys; sys.path.insert(1, sys.argv[1]); import pick_desktop; "
                     "print(pick_desktop.for_time_of_day('sea-lion', datetime.datetime(2026, 11, 7, int(sys.argv[2]))))")
            result = subprocess.run([sys.executable, "-c", asked, str(SESSION_SOURCE_DIR), str(hour)],
                                    env=self.environment, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            return result.stdout.strip()

        self.assertEqual(at(22), "sea-lion-dark")
        self.assertEqual(at(12), "sea-lion")
        # A night desktop that cannot start is passed over.
        shutil.rmtree(self.home / ".local" / "share" / "mavernix" / "themes" / "sea-lion-dark")
        self.assertEqual(at(22), "sea-lion")

    def test_a_choice_whose_theme_is_missing_is_passed_over(self):
        self.choose("sea-lion")
        self.assertEqual(self.picked(), "plain")
        self.choose("no-such-desktop")
        self.assertEqual(self.picked(), "plain")


class TestFeatures(SessionTestCase):
    """features.py: what a feature.toml may say, and which variant holds."""

    def add_feature(self, name, text, **files):
        folder = self.home / ".config" / "mavernix" / "features" / name
        folder.mkdir(parents=True)
        (folder / "feature.toml").write_text(text)
        for file in files.values():
            (folder / file).write_text("import QtQuick\nItem {}\n")

    def write_choices(self, setup, choices):
        path = self.home / ".config" / "mavernix" / f"{setup}.json"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(choices))

    def features(self):
        written = self.home / "plain.json"
        self.run_script("make_shell_config.py", CONFIG_DIR / "plain.toml", written)
        return json.loads(written.read_text())["features"]

    def compositor(self):
        written = self.home / "plain.ini"
        self.run_script("make_wayfire_config.py", CONFIG_DIR / "plain.toml", written)
        settings = configparser.ConfigParser(interpolation=None, strict=False)
        settings.read(written)
        return settings

    def test_every_shipped_feature_is_whole(self):
        shipped = {folder.name for folder in (SHELL_SOURCE_DIR / "features").iterdir()}
        self.assertEqual(set(self.features()), shipped)

    def test_a_variant_can_be_added_to_a_feature(self):
        self.add_feature("mine", 'api = 1\nvariant_of = "notification_center"\n'
                                 '[variants.mine]\ntitle = "Mine"\nfile = "Mine.qml"\n', a="Mine.qml")
        variants = self.features()["notification_center"]["variants"]
        self.assertEqual(list(variants), ["off", "list", "today", "mine"])
        self.assertTrue(Path(variants["mine"]["file"]).is_file())

    def test_broken_features_are_left_out(self):
        self.add_feature("no_file", 'api = 1\ntitle = "A"\ndefault = "a"\n[variants.a]\ntitle = "A"\nfile = "Gone.qml"\n')
        self.add_feature("newer", 'api = 2\ntitle = "B"\ndefault = "b"\n[variants.b]\ntitle = "B"\noff = true\n')
        self.add_feature("no_toml", "= broken")
        self.add_feature("orphan", 'api = 1\nvariant_of = "nothing"\n[variants.a]\ntitle = "A"\noff = true\n')
        found = self.features()
        self.assertIn("notification_center", found)
        self.assertFalse({"no_file", "newer", "no_toml", "orphan"} & set(found))

    def test_values_of_the_wrong_kind_leave_a_feature_out(self):
        # At login the desktop does not start if this ends in an exception.
        wrong = ("5", "true", '["list"]', "{ a = 1 }")
        own = 'api = 1\ntitle = "A"\n{key} = {value}\n{default}[variants.a]\ntitle = "A"\nset = {{ dock = {{ autohide = true }} }}\n'
        for key in ("default", "summary", "area", "since"):
            for number, value in enumerate(wrong):
                self.add_feature(f"{key}_{number}", own.format(key=key, value=value, default=""))
        added = 'api = 1\nvariant_of = {name}\n[variants.{variant}]\ntitle = "A"\noff = true\n{more}'
        for number, value in enumerate(wrong):
            self.add_feature(f"of_{number}", added.format(name=value, variant="x", more=""))
            for key in ("requires_theme", "since", "needs"):
                self.add_feature(f"with_{key}_{number}", added.format(
                    name='"notification_center"', variant=f"x_{key}_{number}",
                    more=f"{key} = {value}\n" if key != "needs" else f"needs = {{ features = {{ dock = [{value}] }} }}\n"))
        found = self.features()
        self.assertEqual(set(found), {folder.name for folder in (SHELL_SOURCE_DIR / "features").iterdir()})
        self.assertEqual(list(found["notification_center"]["variants"]), ["off", "list", "today"])
        self.compositor()

    def test_every_feature_with_files_has_a_place_in_the_shell(self):
        places = set()
        for path in SHELL_SOURCE_DIR.rglob("*.qml"):
            places.update(re.findall(r'FeatureSlot \{[^{}]*?\bfeature: "(\w+)"', path.read_text()))
        with_files = {name for name, feature in self.features().items()
                      if any("file" in variant for variant in feature["variants"].values())}
        self.assertEqual(with_files, places)

    def test_a_new_feature_of_ones_own_is_made_of_settings(self):
        self.add_feature("no_place", 'api = 1\ntitle = "A"\ndefault = "a"\n[variants.a]\ntitle = "A"\nfile = "A.qml"\n',
                         a="A.qml")
        self.add_feature("settings", 'api = 1\ntitle = "B"\n[variants.b]\ntitle = "B"\nset = { dock = { autohide = true } }\n')
        found = self.features()
        self.assertNotIn("no_place", found)
        self.assertIn("settings", found)

    def test_a_variant_of_a_theme_that_is_missing_is_not_offered(self):
        self.add_feature("mine", 'api = 1\nvariant_of = "notification_center"\n[variants.mine]\ntitle = "Mine"\n'
                                 'file = "Mine.qml"\nrequires_theme = "no-such-theme"\n', a="Mine.qml")
        self.assertNotIn("mine", self.features()["notification_center"]["variants"])

    def test_a_feature_that_is_off_takes_its_key_along(self):
        choices = {"shortcuts": {"notification_list": "<super> KEY_N"}}
        self.write_choices("plain", choices)
        self.assertIn("binding_notification_list", self.compositor()["command"])
        self.write_choices("plain", {**choices, "features": {"notification_center": "off"}})
        self.assertNotIn("binding_notification_list", self.compositor()["command"])

    def test_snapping_off_is_off_for_keys_too(self):
        self.assertEqual(self.compositor()["snap-keys"]["left"], "<super> KEY_LEFT")
        self.write_choices("plain", {"window": {"snap_to_edges": False, "snap_keys": False}})
        settings = self.compositor()
        self.assertEqual(settings["snap-keys"]["left"], "none")
        self.assertEqual(settings["move"]["enable_snap"], "false")


class TestSetups(SessionTestCase):
    """setups.py and settle_choices.py: setups, each with its own choices."""

    import_sea_lion = TestPickedDesktop.import_sea_lion

    def setUp(self):
        super().setUp()
        self.choices = self.home / ".config" / "mavernix"
        self.choices.mkdir(parents=True)
        self.environment.pop("DESKTOP_SHELL_SETTINGS", None)

    def setups(self, *arguments):
        return json.loads(self.run_script("setups.py", *arguments))

    def named(self, answer, name):
        return next(setup for setup in answer["setups"] if setup["name"] == name)

    def chosen(self, setup, feature):
        return next(one["chosen"] for one in setup["features"] if one["name"] == feature)

    def config_of(self, name):
        for folder in (self.home / ".local" / "share" / "mavernix" / "config", CONFIG_DIR):
            if (folder / f"{name}.toml").is_file():
                return folder / f"{name}.toml"
        raise AssertionError(name)

    def settle(self, name):
        self.run_script("settle_choices.py", self.config_of(name))

    def held(self, name):
        return json.loads((self.choices / f"{name}.json").read_text())

    def test_only_what_can_start_is_offered(self):
        self.assertEqual([setup["name"] for setup in self.setups("list")["setups"]], ["plain", "plain-remix"])
        self.import_sea_lion()
        answer = self.setups("list")
        self.assertEqual([setup["name"] for setup in answer["setups"]],
                         ["sea-lion", "sea-lion-classic", "sea-lion-remix"])
        self.assertEqual([one["name"] for one in self.named(answer, "sea-lion")["appearances"]],
                         ["sea-lion", "sea-lion-dark"])
        self.assertEqual(self.chosen(self.named(answer, "sea-lion-classic"), "notification_center"), "off")
        self.assertEqual(self.chosen(self.named(answer, "sea-lion-classic"), "window_snapping"), "off")

    def test_a_choice_stays_with_its_setup(self):
        self.setups("pick", "plain", "notification_center", "today")
        answer = self.setups("pick", "plain", "window_snapping", "keys")
        self.assertEqual(self.chosen(self.named(answer, "plain"), "notification_center"), "today")
        self.assertEqual(self.chosen(self.named(answer, "plain"), "window_snapping"), "keys")
        self.assertEqual(self.held("plain")["window"], {"snap_to_edges": False, "snap_keys": True})
        self.assertFalse((self.choices / "plain-remix.json").exists())
        self.assertIn("problem", self.setups("pick", "plain", "notification_center", "no-such"))

    def test_a_feature_is_named_with_the_setups_words(self):
        areas = {one["name"]: one["area"] for one in self.setups("list")["setups"][0]["features"]}
        self.assertEqual(areas["app_grid_search"], "App Grid")

    def test_every_feature_has_a_variant_that_holds(self):
        for one in self.setups("list")["setups"][0]["features"]:
            self.assertNotEqual(one["original"], "", one["name"])

    def test_a_new_setup_is_built_on_a_theme(self):
        self.import_sea_lion()
        self.setups("pick", "sea-lion", "notification_center", "today")
        self.assertEqual([one["name"] for one in self.setups("list")["setups"] if one["base"]], ["sea-lion"])
        answer = self.setups("create", "sea-lion", "My Mix")
        made = self.named(answer, answer["created"])
        self.assertEqual((made["name"], made["title"], made["own"]), ("my-mix", "My Mix", True))
        # As the theme comes, not as the user changed that setup; light and dark.
        self.assertEqual(self.chosen(made, "notification_center"), "list")
        self.assertEqual([one["name"] for one in made["appearances"]], ["my-mix", "my-mix-dark"])
        self.assertEqual(self.setups("create", "sea-lion", "My Mix")["created"], "my-mix-2")
        self.assertIn("problem", self.setups("create", "sea-lion", "  "))
        names = [one["name"] for one in self.setups("remove", "my-mix")["setups"]]
        self.assertNotIn("my-mix", names)
        self.assertFalse((self.home / ".local/share/mavernix/config/my-mix-dark.toml").exists())

    def test_a_new_setup_can_start_as_an_older_version(self):
        self.import_sea_lion()
        answer = self.setups("create", "sea-lion", "Old", "10.6")
        old = self.named(answer, "my-old")
        self.assertEqual({name: self.chosen(old, name) for name in
                          ("notification_center", "window_snapping", "app_grid_folders", "full_screen", "zoom_button")},
                         {"notification_center": "off", "window_snapping": "off", "app_grid_folders": "off",
                          "full_screen": "in_place", "zoom_button": "zoom"})
        # That is how it came: nothing counts as changed.
        self.assertFalse(old["changed"])
        self.assertTrue(all(one["chosen"] == one["original"] for one in old["features"]))
        answer = self.setups("create", "sea-lion", "New", "10.14")
        self.assertEqual(self.chosen(self.named(answer, "my-new"), "notification_center"), "today")
        self.assertIn("problem", self.setups("create", "sea-lion", "Odd", "9.1"))

    def test_a_variant_without_what_it_needs_is_not_picked(self):
        mine = self.choices / "features" / "mine"
        mine.mkdir(parents=True)
        (mine / "feature.toml").write_text('''
            api = 1
            variant_of = "app_grid_folders"
            [variants.on]
            title = "On"
            file = "On.qml"
            needs = { features = { notification_center = ["list", "today"] } }
            [variants.glass]
            title = "Glass"
            file = "On.qml"
            needs = { theme = { "dock.no_such" = true }, because = "No glass here." }
        ''')
        (mine / "On.qml").write_text("")
        self.setups("pick", "plain", "notification_center", "off")
        self.assertIn("needs", self.setups("pick", "plain", "app_grid_folders", "on")["problem"])
        self.assertEqual(self.setups("pick", "plain", "app_grid_folders", "glass")["problem"], "No glass here.")
        self.setups("pick", "plain", "notification_center", "list")
        answer = self.setups("pick", "plain", "app_grid_folders", "on")
        self.assertEqual(self.chosen(self.named(answer, "plain"), "app_grid_folders"), "on")

    def test_a_setup_of_an_older_version_stays_so_when_features_come(self):
        self.import_sea_lion()
        self.setups("create", "sea-lion", "Old", "10.6")
        self.setups("create", "sea-lion", "Plain Mix")
        # What a later Mavernix might bring: on by default, unknown to 10.6.
        later = self.choices / "features" / "later"
        later.mkdir(parents=True)
        (later / "feature.toml").write_text('''
            api = 1
            title = "Later"
            [variants.off]
            title = "Off"
            set = { dock = { labels_later = false } }
            usual_from = "10.0"
            [variants.on]
            title = "On"
            set = { dock = { labels_later = true } }
            usual_from = "10.8"
        ''')
        config = self.config_of("sea-lion")
        config.write_text(config.read_text().replace("[dock]\n", "[dock]\nlabels_later = true\n", 1))
        answer = self.setups("list")
        self.assertEqual(self.chosen(self.named(answer, "my-plain-mix"), "later"), "on")
        self.assertEqual(self.chosen(self.named(answer, "my-old"), "later"), "off")
        self.assertFalse(self.named(answer, "my-old")["changed"])
        # The shell and the dark look go by it too, and the user has the last word.
        written = self.home / "old.json"
        self.run_script("make_shell_config.py", self.config_of("my-old-dark"), written)
        held = json.loads(written.read_text())["config"]
        self.assertEqual((held["dock"]["labels_later"], held["features"]["notification_center"]), (False, "off"))
        answer = self.setups("pick", "my-old", "later", "on")
        self.assertEqual(self.chosen(self.named(answer, "my-old"), "later"), "on")

    def test_a_setup_of_no_known_version_still_starts(self):
        folder = self.home / ".local" / "share" / "mavernix" / "config"
        folder.mkdir(parents=True)
        (folder / "odd.toml").write_text('based_on = "plain"\n[setup]\ntitle = "Odd"\nbehaves_as = "old"\n')
        self.assertEqual(self.chosen(self.named(self.setups("list"), "odd"), "notification_center"), "list")

    def test_only_habits_are_shared_between_setups(self):
        script = textwrap.dedent("""
            import json, sys
            sys.path.insert(0, sys.argv[1])
            from features import load_features
            from user_choices import shared_part
            print(json.dumps([name for name, feature in load_features().items()
                              for variant in feature["variants"].values() if shared_part(variant.get("set", {}))]))
            print(len(load_features()))
        """)
        result = subprocess.run([sys.executable, "-c", script, str(SESSION_SOURCE_DIR)],
                                env=self.environment, capture_output=True, text=True, check=True)
        shared, count = result.stdout.splitlines()
        self.assertEqual(sorted(set(json.loads(shared))), [
            "app_grid_order", "dock_badges", "dock_click", "dock_hiding", "dock_magnification", "minimize_target",
            "overview_group_icons", "quit", "title_double_click", "window_drag_key"])
        self.assertGreater(int(count), 0)
        for shared_feature in set(json.loads(shared)):
            # All of it, or a pick would be torn in two.
            manifest = Path(os.environ["SHELL_SOURCE_DIR"]) / "features" / shared_feature / "feature.toml"
            variants = tomllib.loads(manifest.read_text())["variants"]
            for variant in variants.values():
                self.assertEqual(sum(map(len, variant["set"].values())), 1)

    def test_every_menu_bar_has_a_place_for_what_features_bring(self):
        for config in [CONFIG_DIR / "plain.toml", *LOOKS_DIR.glob("*/*.toml")]:
            listed = tomllib.loads(config.read_text()).get("panel", {}).get("right")
            if listed is not None:
                self.assertIn("notifications", listed, config.name)

    def running(self, name):
        file = self.home / "running.json"
        file.write_text(json.dumps({"desktop": name}))
        self.environment["DESKTOP_SHELL_SETTINGS"] = str(file)

    def test_a_habit_picked_for_one_setup_holds_in_all(self):
        self.settle("plain")
        self.running("plain")
        answer = self.setups("pick", "plain-remix", "dock_magnification", "off")
        for name in ("plain", "plain-remix"):
            self.assertEqual(self.chosen(self.named(answer, name), "dock_magnification"), "off")
        self.assertEqual(self.held("plain"), {"dock": {"magnification": False}})
        self.assertFalse((self.choices / "plain-remix.json").exists())
        # What System Preferences writes shows in every setup too, over an older value there.
        (self.choices / "plain-remix.json").write_text(json.dumps({"dock": {"magnification": False}}))
        (self.choices / "plain.json").write_text(json.dumps({"dock": {"magnification": True}}))
        self.assertEqual(self.chosen(self.named(self.setups("list"), "plain-remix"), "dock_magnification"), "on")
        self.settle("plain-remix")
        self.assertEqual(self.held("plain-remix"), {"dock": {"magnification": True}})

    def test_habits_from_when_each_setup_had_its_own_are_gathered_once(self):
        self.settle("plain")
        self.settle("plain-remix")
        (self.choices / "plain.json").write_text(json.dumps(
            {"dock": {"magnification": True, "icon_size": 40, "window_reflections": True}, "input": {"mouse_speed": 1}}))
        (self.choices / "plain-remix.json").write_text(json.dumps({"dock": {"icon_size": 60}}))
        state = json.loads((self.choices / ".setups.json").read_text())
        del state["shared_habits"]
        (self.choices / ".setups.json").write_text(json.dumps(state))
        self.settle("plain-remix")
        self.assertEqual(self.held("plain-remix"), {"dock": {"icon_size": 60, "magnification": True}})
        # Only once: taken back, it stays so.
        (self.choices / "plain-remix.json").write_text("{}")
        self.settle("plain")
        self.assertEqual(self.held("plain"), {"dock": {"window_reflections": True}})

    def test_reset_keeps_what_every_setup_shares(self):
        (self.choices / "plain.json").write_text(json.dumps(
            {"input": {"keyboard_layout": "de"}, "dock": {"groups": [["foot"]], "window_reflections": True}}))
        answer = self.setups("reset", "plain")
        self.assertFalse(self.named(answer, "plain")["changed"])
        self.assertEqual(self.held("plain"), {"input": {"keyboard_layout": "de"}, "dock": {"groups": [["foot"]]}})

    def test_shared_settings_go_along_and_others_stay(self):
        (self.choices / "plain.json").write_text(json.dumps(
            {"input": {"keyboard_layout": "de"}, "dock": {"groups": [["foot"]], "window_reflections": True}}))
        self.settle("plain")
        self.settle("plain-remix")
        self.assertEqual(self.held("plain-remix"),
                         {"input": {"keyboard_layout": "de"}, "dock": {"groups": [["foot"]]}})
        # Changed there, it comes back; what was taken back there is gone here.
        (self.choices / "plain-remix.json").write_text(json.dumps({"input": {"keyboard_layout": "us"}}))
        self.settle("plain")
        self.assertEqual(self.held("plain"), {"input": {"keyboard_layout": "us"}, "dock": {"window_reflections": True}})

    def test_an_imported_desktop_goes_on_with_what_was_chosen_before_setups(self):
        before = {"input": {"keyboard_layout": "de"}, "dock": {"magnification": True}, "desktop": {"picture": "a.jpg"}}
        (self.choices / "plain.json").write_text(json.dumps(before))
        self.import_sea_lion()
        self.settle("sea-lion-dark")
        self.assertEqual(self.held("sea-lion"), before)
        self.assertEqual(self.held("plain"), before)

    def test_a_file_from_before_is_added_to_and_kept(self):
        self.settle("plain")
        (self.choices / "plain.json").write_text(json.dumps({"input": {"keyboard_layout": "de"}}))
        old = {"input": {"tap_to_click": False}, "window": {"snap_to_edges": False}}
        (self.choices / "plain-remix.json").write_text(json.dumps(old))
        self.settle("plain-remix")
        self.assertEqual(self.held("plain-remix"),
                         {"input": {"tap_to_click": False, "keyboard_layout": "de"}, "window": {"snap_to_edges": False}})
        self.assertEqual(json.loads((self.choices / "plain-remix.json.before-setups").read_text()), old)

    def test_a_damaged_file_is_never_written_over(self):
        self.settle("plain-remix")
        (self.choices / "plain.json").write_text("{ broken")
        self.settle("plain")
        self.assertIn("damaged", self.setups("pick", "plain", "window_snapping", "off")["problem"])
        self.assertEqual((self.choices / "plain.json").read_text(), "{ broken")
        self.assertTrue(self.named(self.setups("list"), "plain")["damaged"])

    def test_a_setup_of_ones_own(self):
        self.setups("pick", "plain", "notification_center", "off")
        answer = self.setups("copy", "plain", "Büro & more")
        name = answer["created"]
        self.assertTrue(self.named(answer, name)["own"])
        self.assertEqual(self.named(answer, name)["title"], "Büro & more")
        self.assertEqual(self.chosen(self.named(answer, name), "notification_center"), "off")
        self.run_script("make_shell_config.py", self.config_of(name), self.home / "own.json")
        # On its own from then on.
        answer = self.setups("pick", name, "notification_center", "list")
        self.assertEqual(self.chosen(self.named(answer, "plain"), "notification_center"), "off")
        self.assertIn("problem", self.setups("remove", "plain"))
        self.assertNotIn(name, [setup["name"] for setup in self.setups("remove", name)["setups"]])
        self.assertFalse((self.choices / f"{name}.json").exists())

    def test_words_reach_the_texts(self):
        answer = self.setups("strings", "plain", json.dumps({"about_computer": "About My Box", "trash": "Bin"}))
        self.assertTrue(answer["restart"])
        written = self.home / "plain.json"
        self.run_script("make_shell_config.py", CONFIG_DIR / "plain.toml", written)
        settings = json.loads(written.read_text())
        self.assertEqual(settings["config"]["about"]["name"], "About My Box")
        self.assertEqual(settings["default_config"]["dock"]["words"]["empty_trash"], "Empty Bin")
        self.assertNotIn("{string:", written.read_text())
        # "" is the setup's own again.
        self.setups("strings", "plain", json.dumps({"trash": "", "about_computer": ""}))
        self.assertEqual(self.held("plain"), {})

    def test_words_go_through_a_file(self):
        file = self.home / "words.toml"
        self.setups("strings", "plain", json.dumps({"trash": "Bin"}))
        self.setups("save-strings", "plain", file)
        self.assertEqual(tomllib.loads(file.read_text())["strings"]["trash"], "Bin")
        file.write_text('trash = "Rubbish"\nunknown = "x"\nsettings = 5\n')
        self.setups("load-strings", "plain-remix", file)
        self.assertEqual(self.held("plain-remix"), {"strings": {"trash": "Rubbish"}})
        file.write_text("not toml at all")
        self.assertIn("problem", self.setups("load-strings", "plain", file))

    def test_every_place_for_a_word_names_one(self):
        known = tomllib.loads((CONFIG_DIR / "plain.toml").read_text())["strings"]
        for config in [*CONFIG_DIR.glob("*.toml"), *LOOKS_DIR.glob("*/*.toml")]:
            for name in re.findall(r"\{string:([^}]*)\}", config.read_text()):
                self.assertTrue(name in known or name == "NAME", f"{config.name} asks for {name}")


PNG = b"\x89PNG\r\n\x1a\n" + b"picture"


class SetupsTestCase(SessionTestCase):
    """What tests of setups.py need, without TestSetups' own tests."""

    import_sea_lion = TestPickedDesktop.import_sea_lion
    setups = TestSetups.setups
    named = TestSetups.named
    config_of = TestSetups.config_of
    settle = TestSetups.settle
    held = TestSetups.held

    def setUp(self):
        super().setUp()
        self.choices = self.home / ".config" / "mavernix"
        self.choices.mkdir(parents=True)
        self.environment.pop("DESKTOP_SHELL_SETTINGS", None)


class TestSetupIcons(SetupsTestCase):
    """The programs' icons and names, which are each setup's own."""

    def test_icons_and_names_stay_with_their_setup(self):
        self.settle("plain")
        self.setups("app-icon", "plain", "firefox", "web-browser")
        answer = self.setups("app-name", "plain", "firefox", "  The   Web ")
        self.assertEqual(self.named(answer, "plain")["app_names"], {"firefox": "The Web"})
        self.settle("plain-remix")
        self.assertEqual(self.named(self.setups("list"), "plain-remix")["app_icons"], {})
        answer = self.setups("icons-from", "plain-remix", "plain")
        self.assertEqual(self.named(answer, "plain-remix")["app_icons"], {"firefox": "web-browser"})
        # A copy: later changes stay where they are made.
        self.setups("app-icon", "plain", "firefox", "")
        self.setups("app-name", "plain", "firefox", "")
        self.assertEqual(self.held("plain"), {})
        self.assertEqual(self.held("plain-remix")["app_names"], {"firefox": "The Web"})

    def test_everyones_icons_go_to_every_setup_once(self):
        self.import_sea_lion()
        icons = {"app_icons": {"firefox": "new"}, "app_names": {"firefox": "Web"}}
        (self.choices / "sea-lion.json").write_text(json.dumps(icons))
        (self.choices / "sea-lion-remix.json").write_text(json.dumps(
            {"app_icons": {"firefox": "old", "gimp": "taken-back"}, "window": {"snap_to_edges": False}}))
        (self.choices / ".setups.json").write_text(json.dumps(
            {"last": "sea-lion", "known": ["sea-lion", "sea-lion-remix"]}))
        self.settle("sea-lion-remix")
        self.assertEqual(self.held("sea-lion-remix"), {**icons, "window": {"snap_to_edges": False}})
        self.assertEqual(self.held("sea-lion-classic"), icons)
        # Only once: what is changed after that stays.
        self.setups("app-icon", "sea-lion-remix", "firefox", "")
        self.settle("sea-lion")
        self.settle("sea-lion-remix")
        self.assertNotIn("app_icons", self.held("sea-lion-remix"))
        self.assertEqual(self.held("sea-lion"), icons)

    def test_an_icon_theme_for_one_setup(self):
        answer = self.setups("icon-theme", "plain", "programs", "Papirus")
        self.assertTrue(answer["restart"])
        self.assertEqual(self.named(answer, "plain")["icon_themes"], {"programs": "Papirus", "dock_and_menu_bar": ""})
        self.setups("icon-theme", "plain", "programs", "")
        self.assertEqual(self.held("plain"), {})
        self.assertIn("problem", self.setups("icon-theme", "plain", "other", "Papirus"))

    def test_hidden_in_the_app_grid_is_hidden_in_every_setup(self):
        self.assertEqual(self.setups("app-shown", "plain", "gimp", "no")["hidden_apps"], ["gimp"])
        self.assertEqual(self.setups("app-shown", "plain", "gimp", "yes")["hidden_apps"], [])


class TestBorrowedParts(SetupsTestCase):
    """[parts]: a part of the look from another theme."""

    def setUp(self):
        super().setUp()
        self.import_sea_lion()
        self.lend("lender", "#aa0000", [14, 18])
        configs = self.home / ".local" / "share" / "mavernix" / "config"
        (configs / "lender.toml").write_text(
            (CONFIG_DIR / "plain.toml").read_text().replace('theme = "plain"', 'theme = "lender"')
            .replace('title = "Plain"', 'title = "Lender"'))

    def lend(self, name, color, size):
        """A theme whose close button is a picture called as any other's."""
        folder = self.user_theme(name, f'''based_on = "plain"
[window.buttons]
size = {size}
[window.buttons.close]
normal = {{ image = "images/close-normal.png" }}
hover = {{ color = "{color}" }}
''')
        (folder / "images").mkdir()
        (folder / "images" / "close-normal.png").write_text(name)
        (folder / "images" / "close-normal@2x.png").write_text(name)

    def shell_settings(self, desktop):
        written = self.home / "out" / f"{desktop}.json"
        self.run_script("make_shell_config.py", self.config_of(desktop), written)
        return json.loads(written.read_text())

    def test_the_buttons_come_with_their_pictures_and_sizes(self):
        own = Path(self.shell_settings("sea-lion")["theme_directory"])
        (own / "images" / "close-normal.png").write_text("own")
        answer = self.setups("part", "sea-lion", "window_buttons", "lender")
        self.assertTrue(answer["restart"])
        part = self.named(answer, "sea-lion")["parts"][0]
        self.assertEqual((part["chosen"], part["original"]), ("lender", ""))
        settings = self.shell_settings("sea-lion")
        folder, buttons = Path(settings["theme_directory"]), settings["theme"]["window"]["buttons"]
        self.assertEqual(buttons["size"], [14, 18])
        picture = folder / buttons["close"]["normal"]["image"]
        self.assertEqual(picture.read_text(), "lender")
        self.assertTrue(picture.with_name("close-normal@2x.png").is_file())
        self.assertEqual((folder / "images" / "close-normal.png").read_text(), "own")
        # The compositor's frames are drawn from the same folder.
        ini = self.home / "out" / "session.ini"
        self.run_script("make_wayfire_config.py", self.config_of("sea-lion"), ini)
        self.assertIn(f"theme = {folder}\n", ini.read_text())
        # Writing it again leaves the folder a running desktop reads alone.
        before = folder.stat().st_ino
        self.shell_settings("sea-lion")
        self.assertEqual(folder.stat().st_ino, before)

    def test_dock_menu_bar_and_menus(self):
        folder = self.user_theme("glass", '''based_on = "plain"
[dock.shelf]
background = { image = "images/shelf.png" }
[dock.icons]
"view-app-grid" = "images/lent.svg"
[panel]
text_color = "#010203"
[menu]
corner_radius = 7
''')
        (folder / "images").mkdir()
        (folder / "images" / "shelf.png").write_text("glass")
        configs = self.home / ".local" / "share" / "mavernix" / "config"
        (configs / "glass.toml").write_text(
            (CONFIG_DIR / "plain.toml").read_text().replace('theme = "plain"', 'theme = "glass"'))
        own = self.shell_settings("lender")["theme"]
        for part in ("dock", "menu_bar", "menus"):
            answer = self.setups("part", "lender", part, "glass")
        chosen = {part["name"]: part["chosen"] for part in self.named(answer, "lender")["parts"]}
        self.assertEqual(chosen, {"window_buttons": "", "dock": "glass", "menu_bar": "glass", "menus": "glass"})
        settings = self.shell_settings("lender")
        mixed = settings["theme"]
        shelf = Path(settings["theme_directory"]) / mixed["dock"]["shelf"]["background"]["image"]
        self.assertEqual(shelf.read_text(), "glass")
        self.assertEqual((mixed["panel"]["text_color"], mixed["menu"]["corner_radius"]), ("#010203", 7))
        # The pictures for icons in the Dock stay the theme's own.
        self.assertEqual(mixed["dock"]["icons"], own["dock"]["icons"])
        self.assertEqual(mixed["window"]["buttons"], own["window"]["buttons"])
        # A theme with no pictures of its own does not get the lender's.
        self.setups("part", "sea-lion", "dock", "glass")
        self.assertNotIn("lent.svg", json.dumps(self.shell_settings("sea-lion")["theme"]["dock"]))

    def test_a_file_that_changed_is_read_again(self):
        sys.path.insert(0, str(SESSION_SOURCE_DIR))
        self.addCleanup(sys.path.remove, str(SESSION_SOURCE_DIR))
        from toml_text import read_toml
        file = self.home / "one.toml"
        file.write_text("[a]\nb = 1\n")
        read_toml(file)["a"]["b"] = 5
        self.assertEqual(read_toml(file), {"a": {"b": 1}})
        file.write_text("[a]\nb = 22\n")
        self.assertEqual(read_toml(file), {"a": {"b": 22}})

    def test_back_to_its_own(self):
        self.setups("part", "sea-lion", "window_buttons", "lender")
        answer = self.setups("part", "sea-lion", "window_buttons", "")
        self.assertEqual(self.named(answer, "sea-lion")["parts"][0]["chosen"], "")
        self.assertEqual(self.held("sea-lion"), {})
        self.assertIn("problem", self.setups("part", "sea-lion", "window_buttons", "nowhere"))
        self.assertIn("problem", self.setups("part", "sea-lion", "wheels", "lender"))

    def test_a_dark_look_borrows_from_the_dark_look(self):
        themes = self.home / ".local" / "share" / "mavernix" / "themes"
        theme = themes / "sea-lion-dark" / "theme.toml"
        theme.write_text(theme.read_text().replace("edge_inset = 6", "edge_inset = 61"))
        configs = self.home / ".local" / "share" / "mavernix" / "config"
        (configs / "lender-dark.toml").write_text('based_on = "lender"\nappearance = "Dark"\n')
        self.setups("part", "lender", "window_buttons", "sea-lion")
        self.assertEqual(self.shell_settings("lender")["theme"]["window"]["buttons"]["edge_inset"], 6)
        self.assertEqual(self.shell_settings("lender-dark")["theme"]["window"]["buttons"]["edge_inset"], 61)

    def test_a_theme_that_is_gone_does_not_stop_the_desktop(self):
        self.setups("part", "sea-lion", "window_buttons", "lender")
        shutil.rmtree(self.home / ".local" / "share" / "mavernix" / "themes" / "lender")
        settings = self.shell_settings("sea-lion")
        self.assertEqual(settings["theme"]["window"]["buttons"]["size"], [16, 16])
        self.assertEqual(self.named(self.setups("list"), "sea-lion")["parts"][0]["chosen"], "")

    def test_a_shared_setup_names_the_theme(self):
        name = self.setups("create", "sea-lion", "Mix")["created"]
        self.setups("part", name, "window_buttons", "lender")
        file = self.home / "mix.toml"
        self.setups("export", name, file)
        self.assertEqual(tomllib.loads(file.read_text())["settings"]["parts"], {"window_buttons": "lender"})
        answer = self.setups("import", file, "Again")
        self.assertEqual(self.named(answer, answer["created"])["parts"][0]["chosen"], "lender")
        shutil.rmtree(self.home / ".local" / "share" / "mavernix" / "themes" / "lender")
        notes = self.setups("inspect", file)["offered"]["notes"]
        self.assertTrue(any("lender" in note for note in notes), notes)
        file.write_text(file.read_text().replace('"lender"', '"../../lender"'))
        answer = self.setups("import", file, "Third")
        self.assertEqual(self.named(answer, answer["created"])["parts"][0]["original"], "")


class TestSharedSetups(SetupsTestCase):
    """share_setups.py: a setup as a file for others."""

    def setUp(self):
        super().setUp()
        self.file = self.home / "mix.zip"

    def everything(self):
        """Every file of the user's, to see that nothing was changed."""
        return {path: path.read_bytes() for path in self.home.rglob("*")
                if path.is_file() and path != self.file and ".cache" not in path.parts}

    def shared(self, text, **pictures):
        with zipfile.ZipFile(self.file, "w", zipfile.ZIP_DEFLATED) as archive:
            archive.writestr("setup.toml", text)
            for name, data in pictures.items():
                archive.writestr(f"icons/{name}.png", data)

    def refused(self, saying):
        before = self.everything()
        for command in (("inspect", self.file), ("import", self.file, "Mix")):
            self.assertIn(saying, self.setups(*command).get("problem", ""), command)
        self.assertEqual(self.everything(), before)

    def make_mix(self):
        self.import_sea_lion()
        name = self.setups("create", "sea-lion", "Mix", "10.6")["created"]
        picture = self.home / "Pictures" / "web.png"
        picture.parent.mkdir()
        picture.write_bytes(PNG)
        (self.choices / f"{name}.json").write_text(json.dumps({
            "features": {"notification_center": "today"}, "dock": {"magnification": True, "groups": [["private"]],
                                                                   "trash_command": ["evil"]},
            "commands": {"terminal": {"run": ["evil"]}}, "input": {"keyboard_layout": "de"},
            "desktop": {"picture": "/home/me/secret.jpg"}, "strings": {"trash": "Bin"},
            "app_icons": {"firefox": str(picture), "gimp": "web-browser", "gone": "/no/such.png"},
            "app_names": {"firefox": "Web"}}))
        return name

    def test_there_and_back(self):
        name = self.make_mix()
        answer = self.setups("export", name, self.file, "pictures")
        self.assertEqual(self.named(answer, name)["own_pictures"], 1)
        self.assertEqual(len(answer["exported"]["notes"]), 2)
        with zipfile.ZipFile(self.file) as archive:
            self.assertEqual(sorted(archive.namelist()), ["icons/1.png", "setup.toml"])
            text = archive.read("setup.toml").decode()
        for private in ("private", "evil", "keyboard", "secret", str(self.home), "trash_command"):
            self.assertNotIn(private, text)

        offered = self.setups("inspect", self.file)["offered"]
        self.assertEqual((offered["title"], offered["theme"], offered["icons"]), ("Mix 2", "Sea Lion", 2))
        answer = self.setups("import", self.file, offered["title"])
        made = self.named(answer, answer["created"])
        self.assertEqual([one["name"] for one in made["appearances"]], ["my-mix-2", "my-mix-2-dark"])
        chosen = {one["name"]: one["chosen"] for one in made["features"]}
        mine = {one["name"]: one["chosen"] for one in self.named(answer, name)["features"]}
        self.assertEqual(chosen, mine)
        self.assertEqual((chosen["notification_center"], chosen["window_snapping"]), ("today", "off"))
        self.assertEqual(made["strings"]["trash"]["text"], "Bin")
        self.assertEqual((made["changed"], made["own"], made["app_names"]), (False, True, {"firefox": "Web"}))
        # The picture is a copy of its own.
        picture = Path(made["app_icons"]["firefox"])
        self.assertEqual(picture.read_bytes(), PNG)
        self.assertNotEqual(picture.parent, self.home / "Pictures")
        # It stays while another setup uses it.
        self.setups("icons-from", "sea-lion", made["name"])
        self.setups("remove", made["name"])
        self.assertTrue(picture.is_file())
        again = self.setups("import", self.file, "Again")["created"]
        self.assertEqual(len(list(picture.parent.parent.iterdir())), 2)
        self.setups("remove", again)
        self.assertEqual(list(picture.parent.parent.iterdir()), [picture.parent])

    def test_icons_go_alone_into_any_setup(self):
        name = self.make_mix()
        notes = self.setups("export-icons", name, self.file, "pictures")["exported"]["notes"]
        self.assertEqual(len(notes), 1, notes)
        with zipfile.ZipFile(self.file) as archive:
            held = tomllib.loads(archive.read("setup.toml").decode())
        self.assertEqual(set(held), {"format", "holds", "title", "app_icons", "app_names"})
        self.setups("app-icon", "sea-lion", "vlc", "video")
        answer = self.setups("import-icons", "sea-lion", self.file)
        self.assertEqual((answer["icons_added"]["icons"], answer["icons_added"]["names"]), (2, 1))
        made = self.named(answer, "sea-lion")
        self.assertEqual((made["app_icons"]["gimp"], made["app_icons"]["vlc"]), ("web-browser", "video"))
        self.assertEqual(Path(made["app_icons"]["firefox"]).read_bytes(), PNG)
        self.assertEqual(made["app_names"], {"firefox": "Web"})
        # It is no setup; but a setup's file gives its icons.
        self.assertIn("only app icons", self.setups("inspect", self.file)["problem"])
        self.setups("export", name, self.file, "pictures")
        self.assertEqual(self.setups("import-icons", "sea-lion-remix", self.file)["icons_added"]["icons"], 2)
        # Nothing chosen, nothing to save.
        self.assertIn("problem", self.setups("export-icons", "sea-lion-classic", self.file))
        self.file.write_text("format = 1\nholds = \"icons\"\n")
        self.assertIn("problem", self.setups("import-icons", "sea-lion", self.file))

    def test_without_the_pictures_it_is_a_text(self):
        name = self.make_mix()
        file = self.home / "mix.toml"
        notes = self.setups("export", name, file)["exported"]["notes"]
        self.assertTrue(any("of your own was left out" in note for note in notes), notes)
        self.assertEqual(tomllib.loads(file.read_text())["app_icons"], {"gimp": "web-browser"})
        self.assertIn("created", self.setups("import", file, "Text"))

    def test_a_themes_own_pictures_are_named_not_copied(self):
        self.import_sea_lion()
        theme = self.home / ".local" / "share" / "mavernix" / "themes" / "sea-lion"
        (theme / "own.png").write_bytes(PNG)
        self.setups("app-icon", "sea-lion", "firefox", theme / "own.png")
        self.setups("export", "sea-lion", self.file, "pictures")
        self.assertEqual(tomllib.loads(self.file.read_text())["app_icons"], {"firefox": "theme:sea-lion/own.png"})
        answer = self.setups("import", self.file, "Named")
        self.assertEqual(self.named(answer, answer["created"])["app_icons"], {"firefox": str(theme / "own.png")})

    def test_a_missing_theme_ends_it_before_anything(self):
        self.setups("list")
        self.shared('format = 1\nbase = "sea-lion"\nbase_title = "Sea Lion"\n[app_icons]\na = "icons/a.png"\n', a=PNG)
        self.refused("needs the theme “Sea Lion”")
        self.shared('format = 1\nbase = "../../etc/passwd"\n')
        self.refused("needs the theme")

    def test_files_that_are_no_setups(self):
        self.setups("list")
        self.refused("There is no file")
        for content in (b"", b"\x00\xff nothing", b"title = 5\n", b"[broken", PNG):
            self.file.write_bytes(content)
            self.refused("is not a setup")
        self.shared('format = 2\nbase = "plain"\n')
        self.refused("newer Mavernix")
        with zipfile.ZipFile(self.file, "w") as archive:
            archive.writestr("other.txt", "x")
        self.refused("is not a setup")
        self.shared('format = 1\nbase = "plain"\n', a=b"\0" * 10_000_001)
        self.refused("too large")
        self.shared('format = 1\nbase = "plain"\n' + "# long\n" * 200)
        damaged = bytearray(self.file.read_bytes())
        damaged[45:60] = b"\xff" * 15
        self.file.write_bytes(damaged)
        self.refused("damaged")
        # No such kind of block, which every zlib refuses: the data starts after
        # the entry's header (30 bytes) and name.
        damaged[30 + len("setup.toml")] = 0x07
        self.file.write_bytes(damaged)
        self.refused("damaged")
        with zipfile.ZipFile(self.file, "w", zipfile.ZIP_BZIP2) as archive:
            archive.writestr("setup.toml", 'format = 1\nbase = "plain"\n')
        self.refused("cannot be unpacked")

    def test_a_strangers_file_brings_no_commands_and_no_other_files(self):
        self.shared(textwrap.dedent("""
            format = 1
            title = "<img src='http://x'>Nice\\nname"
            base = "plain"
            theme = "other"
            based_on = "other"
            behaves_as = "10.6; rm"
            [settings.commands.terminal]
            run = ["evil"]
            [settings.dock]
            trash_command = ["evil"]
            icon_size = 100000
            magnification = 1
            autohide = true
            [settings.window]
            button_side = "left\\n[command]\\nbinding_x = <super> KEY_X"
            [settings.desktop]
            picture = "../../../etc/passwd"
            [settings.strings]
            trash = "<b>Bin</b>"
            unknown = "x"
            [app_icons]
            a = "/etc/passwd"
            b = "theme:plain/../../x.png"
            c = "icons/../../x.png"
            d = "icons/d.png"
            "../e" = "web-browser"
            f = "web-browser"
        """), d=b"#!/bin/sh")
        with zipfile.ZipFile(self.file, "a") as archive:
            archive.writestr("icons/../../x.png", PNG)
            archive.writestr("/tmp/x.png", PNG)
        offered = self.setups("inspect", self.file)["offered"]
        self.assertEqual(offered["title"], "img src='http://x'Nice name")
        answer = self.setups("import", self.file, "Odd")
        config = tomllib.loads(self.config_of(answer["created"]).read_text())
        self.assertEqual({key: value for key, value in config.items() if key != "setup"},
                         {"based_on": "plain", "dock": {"autohide": True}, "strings": {"trash": "bBin/b"},
                          "app_icons": {"f": "web-browser"}, "app_names": {}})
        self.assertNotIn("behaves_as", config["setup"])
        self.assertFalse((self.home / ".local/share/mavernix/setup-icons").exists())

    def test_smaller_gaps_are_told(self):
        self.shared(textwrap.dedent("""
            format = 1
            title = "Gaps"
            base = "plain"
            [settings.features]
            notification_center = "mine"
            no_such = "on"
            [settings.icons]
            programs = "No-Such-Icons"
            [settings.sounds]
            pack = "No-Such-Pack"
            [app_names]
            "no.such.app" = "Mine"
        """))
        notes = " ".join(self.setups("inspect", self.file)["offered"]["notes"])
        for part in ("Notification Center", "No Such", "No-Such-Icons", "No-Such-Pack", "no.such.app"):
            self.assertIn(part, notes)
        answer = self.setups("import", self.file, "Gaps")
        self.assertEqual(self.named(answer, answer["created"])["icon_themes"]["programs"], "")

    def test_what_would_not_start_is_not_added(self):
        self.setups("list")
        self.shared('format = 1\nbase = "plain"\n[settings.window]\nbutton_side = "middle"\n')
        before = self.everything()
        self.assertIn("would not start here", self.setups("import", self.file, "Bad")["problem"])
        self.assertEqual(self.everything(), before)


class TestNoThemeInTheCode(unittest.TestCase):
    """The code asks for a value or a feature's variant, never which theme it
    is under (docs/features.md): else every new theme needs new code."""

    NAMES = re.compile(r"sea[-_ ]?lion|mojave|mavericks|yosemite|snow[-_ ]?leopard", re.I)

    def test_shell_session_and_compositor_name_no_theme(self):
        source = SHELL_SOURCE_DIR.parent
        found = []
        for part in ("shell", "session", "compositor"):
            for path in (source / part).rglob("*"):
                if path.suffix not in (".qml", ".js", ".py", ".cpp", ".hpp") or not path.is_file():
                    continue
                text = path.read_text()
                # Comments and docstrings may say where something comes from.
                if path.suffix == ".py":
                    text = re.sub(r'"""[\s\S]*?"""', lambda block: "\n" * block.group().count("\n"), text)
                    text = re.sub(r"#.*", "", text)
                else:
                    text = re.sub(r"/\*[\s\S]*?\*/", lambda block: "\n" * block.group().count("\n"), text)
                    text = re.sub(r"(?<!:)//.*", "", text)
                found += [f"{path.relative_to(source)}:{number}: {line.strip()}"
                          for number, line in enumerate(text.splitlines(), 1) if self.NAMES.search(line)]
        self.assertEqual(found, [])


class TestThemeSchedule(unittest.TestCase):
    """theme_schedule.py: which desktop the clock wants."""

    SCHEDULE = {"enabled": True, "day": "sea-lion", "night": "sea-lion-dark",
                "night_from": "19:00", "day_from": "07:00"}

    def wanted(self, time, **changes):
        sys.path.insert(0, str(SESSION_SOURCE_DIR))
        try:
            import theme_schedule
        finally:
            del sys.path[0]
        return theme_schedule.wanted_desktop({**self.SCHEDULE, **changes}, theme_schedule.minutes_of(time))

    def test_a_night_that_runs_past_midnight(self):
        self.assertEqual(self.wanted("06:59"), "sea-lion-dark")
        self.assertEqual(self.wanted("07:00"), "sea-lion")
        self.assertEqual(self.wanted("18:59"), "sea-lion")
        self.assertEqual(self.wanted("19:00"), "sea-lion-dark")
        self.assertEqual(self.wanted("00:00"), "sea-lion-dark")

    def test_a_night_within_one_day(self):
        self.assertEqual(self.wanted("01:00", night_from="00:30", day_from="06:00"), "sea-lion-dark")
        self.assertEqual(self.wanted("12:00", night_from="00:30", day_from="06:00"), "sea-lion")

    def test_off_or_unclear_wants_nothing(self):
        self.assertIsNone(self.wanted("22:00", enabled=False))
        self.assertIsNone(self.wanted("22:00", night=""))
        self.assertIsNone(self.wanted("22:00", night="sea-lion"))
        # As the shell: a time it can't read, or none between the two, turns it all off.
        for odd in ("7 pm", "19:0", "7:5", " 19:00", "+19:00", "24:00"):
            self.assertIsNone(self.wanted("22:00", night_from=odd), odd)
        self.assertIsNone(self.wanted("22:00", night_from="07:00"))
        self.assertEqual(self.wanted("22:00", night_from="7:30"), "sea-lion-dark")


class TestThemes(SessionTestCase):
    def check(self, theme_folder):
        return self.run_script("check_theme.py", theme_folder, may_fail=True)

    def test_plain_follows_the_format(self):
        result = self.check(THEMES_DIR / "plain")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_a_misspelt_key_is_named(self):
        folder = self.user_theme("misspelt", 'based_on = "plain"\n[menu]\nbackgrund = "#000000"\n')
        result = self.check(folder)
        self.assertEqual(result.returncode, 1)
        self.assertIn("menu.backgrund", result.stdout)

    def test_a_theme_built_on_another(self):
        folder = self.user_theme("darker", 'based_on = "plain"\n[menu]\nbackground = "#000000"\n'
                                 '[panel]\nbackground = { image = "images/panel.png" }\n')
        (folder / "images").mkdir()
        (folder / "images" / "trash-full.svg").write_text("<svg/>")
        config = self.home / "darker.toml"
        config.write_text((CONFIG_DIR / "plain.toml").read_text().replace('theme = "plain"', 'theme = "darker"'))

        written = self.home / "darker.json"
        self.run_script("make_shell_config.py", config, written)
        settings = json.loads(written.read_text())
        theme = settings["theme"]
        self.assertEqual(theme["menu"]["background"], "#000000")
        # A fill is taken whole: plain's colour does not stay beside the picture.
        self.assertEqual(theme["panel"]["background"], {"image": "images/panel.png"})
        self.assertIn("height", theme["panel"])

        joined = Path(settings["theme_directory"])
        self.assertEqual((joined / "images" / "trash-full.svg").read_text(), "<svg/>")
        self.assertTrue((joined / "images" / "app-grid.svg").is_file())

    def test_a_missing_icon_theme_is_replaced_by_an_installed_one(self):
        self.user_theme("odd-icons", 'based_on = "plain"\n[icons]\ntheme = "NoSuchIcons"\n')
        icons = self.home / "data-dir" / "icons" / "breeze"
        icons.mkdir(parents=True)
        (icons / "index.theme").write_text("[Icon Theme]\nName=Breeze\n")
        self.environment["XDG_DATA_DIRS"] = str(self.home / "data-dir")
        config = self.home / "odd-icons.toml"
        config.write_text((CONFIG_DIR / "plain.toml").read_text().replace('theme = "plain"', 'theme = "odd-icons"'))

        written = self.home / "odd-icons.json"
        self.run_script("make_shell_config.py", config, written)
        self.assertEqual(json.loads(written.read_text())["theme"]["icons"]["theme"], "breeze")

    def icon_themes_picked(self, picked):
        """The shell settings' icon themes on plain, for programs and for the
        shell itself, when the user picked `picked` (Settings, App Style)."""
        for installed in ("breeze", "Papirus"):
            icons = self.home / "data-dir" / "icons" / installed
            icons.mkdir(parents=True, exist_ok=True)
            (icons / "index.theme").write_text(f"[Icon Theme]\nName={installed}\n")
        self.environment["XDG_DATA_DIRS"] = str(self.home / "data-dir")
        choices = self.home / ".config" / "mavernix" / "plain.json"
        choices.parent.mkdir(parents=True, exist_ok=True)
        choices.write_text(json.dumps({"icons": picked}))

        written = self.home / "plain.json"
        self.run_script("make_shell_config.py", CONFIG_DIR / "plain.toml", written)
        settings = json.loads(written.read_text())
        return settings["theme"]["icons"]["theme"], settings["shell_icon_theme"]

    def test_the_users_icon_theme_takes_the_themes_place(self):
        self.assertEqual(self.icon_themes_picked({"programs": "Papirus", "dock_and_menu_bar": "breeze"}),
                         ("Papirus", "breeze"))

    def test_programs_icons_leave_the_docks_alone(self):
        # plain's own is Adwaita; installed here only as the stand-in breeze.
        self.assertEqual(self.icon_themes_picked({"programs": "Papirus"}), ("Papirus", "breeze"))

    def test_a_picked_icon_theme_that_is_gone_is_replaced(self):
        self.assertEqual(self.icon_themes_picked({"programs": "Uninstalled", "dock_and_menu_bar": "Gone"}),
                         ("breeze", "breeze"))


class TestWindowAnimations(SessionTestCase):
    def test_pop_is_our_plugins_and_can_be_shortened(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        theme = {"animation": {"window_open": {"kind": "pop", "duration_ms": 200, "curve": "ease-out"}}}
        sections, plugins = make_wayfire_config.animation_sections(theme)
        self.assertIn("themed-open-close", plugins)
        self.assertIn("open_animation = pop", sections[0])
        # Not X11 menus, which Wayland menus are not either.
        self.assertIn('enabled_for = type equals "toplevel"', sections[0])
        self.assertIn(["[themed-open-close]", "pop_duration = 200ms circle"], sections)

        # A desktop's [window] quick_open_close_ms keeps the curve.
        make_wayfire_config.shorten_open_and_close(sections, 120)
        self.assertIn(["[themed-open-close]", "pop_duration = 120ms circle"], sections)

    def test_open_close_toggle_keeps_minimize_and_resize_animations(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        theme = {
            "animation": {
                "window_open": {"kind": "pop", "duration_ms": 200, "curve": "ease-out"},
                "window_close": {"kind": "fade", "duration_ms": 120, "curve": "linear"},
                "minimize": {"kind": "genie", "duration_ms": 500},
                "window_resize": {"kind": "blend", "duration_ms": 320, "curve": "ease-in-out"},
            }
        }
        sections, plugins = make_wayfire_config.animation_sections(theme, enabled=False)
        self.assertIn("open_animation = none", sections[0])
        self.assertIn("close_animation = none", sections[0])
        self.assertNotIn("themed-open-close", plugins)
        self.assertIn("minimize_animation = genie", sections[0])
        self.assertIn("themed-minimize", plugins)
        self.assertIn(["[themed-minimize]", "genie_duration = 500ms linear"], sections)
        self.assertIn(["[grid]", "type = crossfade", "duration = 320ms sigmoid"], sections)

    def test_minimize_effect_overrides_theme_independently(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        theme = {
            "animation": {
                "window_open": {"kind": "pop", "duration_ms": 200, "curve": "ease-out"},
                "minimize": {"kind": "genie", "duration_ms": 500},
            }
        }
        sections, plugins = make_wayfire_config.animation_sections(
            theme, enabled=False, minimize_effect="scale")
        self.assertIn("open_animation = none", sections[0])
        self.assertIn("close_animation = none", sections[0])
        self.assertIn("minimize_animation = scale", sections[0])
        self.assertIn("themed-minimize", plugins)
        self.assertIn(["[themed-minimize]", "scale_duration = 200ms linear"], sections)

        sections_genie, _ = make_wayfire_config.animation_sections(
            {"animation": {"minimize": {"kind": "scale", "duration_ms": 150}}},
            enabled=True, minimize_effect="genie")
        self.assertIn("minimize_animation = genie", sections_genie[0])
        self.assertIn(["[themed-minimize]", "genie_duration = 500ms linear"], sections_genie)


class TestUncoveredColour(SessionTestCase):
    def test_pushed_desktop_uncovers_the_lists_colour(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        theme = {"animation": {"notification_list": {"kind": "push"}},
                 "notifications": {"list": {"background": {"gradient": ["#000000", "#336699", "#ffffff"]}}}}
        self.assertEqual(make_wayfire_config.uncovered_color_lines(theme),
                         ["background_color = 0.200 0.400 0.600 1.000"])
        theme["notifications"]["list"]["background"] = {"color": "#ff000080"}
        self.assertEqual(make_wayfire_config.uncovered_color_lines(theme),
                         ["background_color = 1.000 0.000 0.000 0.502"])
        # A list that slides in over the desktop uncovers nothing.
        theme["animation"]["notification_list"]["kind"] = "slide"
        self.assertEqual(make_wayfire_config.uncovered_color_lines(theme), [])


class TestScreenScale(SessionTestCase):
    def test_a_stretched_mode_is_less_dense(self):
        # A dense panel shown at half its width is drawn at once, not twice.
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        panel = {"eDP-1": {"width": 2560, "dpi": 227.0}}
        with unittest.mock.patch.object(make_wayfire_config, "connected_screens", return_value=panel):
            native = make_wayfire_config.display_sections({})
            stretched = make_wayfire_config.display_sections(
                {"display": {"screens": {"eDP-1": {"mode": "1280x800@60000"}}}})
        self.assertIn("scale = 2", native[0])
        self.assertIn("scale = 1", stretched[0])

    def test_a_size_the_screen_does_not_list_gets_its_timings(self):
        # Wayfire sets only a listed size on a real screen; any other is
        # added to the list from a modeline, here as `cvt -r 1920 1200 120`.
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        panel = {"eDP-1": {"width": 2560, "dpi": 227.0, "sizes": {"2560x1600"}}}

        def written(mode):
            with unittest.mock.patch.object(make_wayfire_config, "connected_screens", return_value=panel):
                return make_wayfire_config.display_sections({"display": {"screens": {"eDP-1": {"mode": mode}}}})[0]

        self.assertIn("custom_mode = 317.00 1920 1968 2000 2080 1200 1203 1209 1271 +hsync -vsync",
                      written("1920x1200@120000"))
        self.assertFalse(any(line.startswith("custom_mode") for line in written("2560x1600@120000")))


    def test_an_unplaced_screen_keeps_where_it_is(self):
        # With several screens, rewriting the config keeps the running
        # arrangement; the config's own position still wins.
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        screens = {"DP-1": {"width": 2560, "height": 1440, "dpi": 93.0},
                   "HDMI-A-1": {"width": 1920, "height": 1080, "dpi": 96.0}}
        current = {"DP-1": {"position": "0,0", "width": 2560}, "HDMI-A-1": {"position": "2560,300", "width": 1920}}
        with unittest.mock.patch.object(make_wayfire_config, "connected_screens", return_value=screens), \
                unittest.mock.patch.object(make_wayfire_config, "screen_positions", return_value=current):
            kept = make_wayfire_config.display_sections({})
            placed = make_wayfire_config.display_sections(
                {"display": {"screens": {"HDMI-A-1": {"position": "0,1440"}}}})
            # DP-1 at scale 2 is half as wide, and HDMI-A-1 would stand off by itself.
            rescaled = make_wayfire_config.display_sections({"display": {"screens": {"DP-1": {"scale": 2}}}})
        self.assertIn("position = 2560,300", kept[1])
        self.assertIn("position = 0,1440", placed[1])
        self.assertEqual(1, sum(line.startswith("position") for line in placed[1]))
        self.assertFalse(any(line.startswith("position") for section in rescaled for line in section))

    def test_placed_screens_touch_again_after_a_change_of_size(self):
        # DP-1 at scale 2 is half as wide: HDMI-A-1, placed beside it at its
        # old width, is moved back to its edge instead of standing apart.
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        screens = {"DP-1": {"width": 2560, "height": 1440, "dpi": 93.0},
                   "HDMI-A-1": {"width": 1920, "height": 1080, "dpi": 96.0}}
        placed = {"DP-1": {"position": "0,0"}, "HDMI-A-1": {"position": "2560,0"}}
        with unittest.mock.patch.object(make_wayfire_config, "connected_screens", return_value=screens), \
                unittest.mock.patch.object(make_wayfire_config, "screen_positions", return_value={}):
            same = make_wayfire_config.display_sections({"display": {"screens": placed}})
            placed["DP-1"]["scale"] = 2
            rescaled = make_wayfire_config.display_sections({"display": {"screens": placed}})
        self.assertIn("position = 2560,0", same[1])
        self.assertIn("position = 0,0", rescaled[0])
        self.assertIn("position = 1280,0", rescaled[1])


class TestRefreshDesktops(SessionTestCase):
    def test_an_imported_desktop_is_brought_up_to_date(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import refresh_desktops
        finally:
            del sys.path[:2]
        folder = Path(self.folder.name)
        looks = folder / "looks"
        (looks / "lion").mkdir(parents=True)
        (looks / "lion" / "look.toml").write_text('desktops = ["lion", "lion-dark"]\n')
        (looks / "lion" / "lion.toml").write_text('theme = "lion"\nnew_word = "Zoom"\n')
        (looks / "lion" / "lion-dark.toml").write_text('theme = "lion-dark"\n')
        (looks / "other").mkdir()
        (looks / "other" / "look.toml").write_text('desktops = ["other"]\n')
        (looks / "other" / "other.toml").write_text('theme = "other"\n')
        configs = folder / "configs"
        configs.mkdir()
        # Imported before records were kept, and up to date: one stale, one not.
        (configs / "lion.toml").write_text('theme = "lion"\n')
        (configs / "lion-dark.toml").write_text('theme = "lion-dark"\n')

        self.assertEqual(refresh_desktops.refresh(looks, configs), ["lion"])
        self.assertIn("new_word", (configs / "lion.toml").read_text())
        # Without a record it may have been changed by hand, so it is kept.
        self.assertEqual((configs / "lion.toml.before-update").read_text(), 'theme = "lion"\n')
        # A look never imported is not added.
        self.assertFalse((configs / "other.toml").exists())

        # Next time, a copy as it was installed is replaced without a spare.
        (configs / "lion.toml.before-update").unlink()
        (looks / "lion" / "lion.toml").write_text('theme = "lion"\nnewer_word = "Zoom"\n')
        self.assertEqual(refresh_desktops.refresh(looks, configs), ["lion"])
        self.assertFalse((configs / "lion.toml.before-update").exists())
        self.assertEqual(refresh_desktops.refresh(looks, configs), [])


class TestSeaLionUpdates(unittest.TestCase):
    """Sea Lion's updates.toml carries tables to themes imported before they
    existed: the App Store's and the menus' fade. Each is a copy of what an
    import writes, so it must stay the same as make_theme's, and Sea Lion
    Dark's App Store table must have the same keys."""

    def setUp(self):
        sys.path.insert(0, str(LOOKS_DIR.parent))
        self.addCleanup(sys.path.remove, str(LOOKS_DIR.parent))
        import make_theme
        self.make_theme = make_theme
        with open(LOOKS_DIR / "sea-lion" / "updates.toml", "rb") as file:
            self.updates = {update["revision"]: update for update in tomllib.load(file)["update"]}

    def test_the_light_table_is_the_imports(self):
        made = tomllib.loads(self.make_theme.APP_STORE_TABLE + self.make_theme.APP_STORE_STAND_INS)
        self.assertEqual(self.updates[2]["themes"], ["sea-lion"])
        self.assertEqual(self.updates[2]["settings"]["app_store"], made["app_store"])

    def test_the_dark_table_has_the_same_keys(self):
        self.assertEqual(self.updates[3]["themes"], ["sea-lion-dark"])
        self.assertEqual(self.updates[3]["settings"]["app_store"].keys(), self.updates[2]["settings"]["app_store"].keys())
        self.assertEqual(self.updates[3]["settings"]["fonts"], self.updates[2]["settings"]["fonts"])

    def test_older_themes_get_the_imports_menu_fade(self):
        made = tomllib.loads(self.make_theme.MENU_CLOSE_TABLE)
        self.assertNotIn("themes", self.updates[5])
        self.assertEqual(self.updates[5]["settings"]["animation.menu_close"], made["animation"]["menu_close"])

    def test_older_light_themes_get_the_imports_panel_edge(self):
        self.assertEqual(self.updates[8]["themes"], ["sea-lion"])
        [correction] = self.updates[8]["corrections"]
        self.assertEqual((correction["table"], correction["key"]), ("panel", "separator"))
        self.assertEqual(correction["now"], [self.make_theme.PANEL_EDGE])


class TestSeaLionMusic(unittest.TestCase):
    """Bandstand's [music] table names pictures make_music_pictures cuts from
    iTunes' resource files, which the import must take from the installer;
    Sea Lion Dark writes ProKit's under the same names."""

    def setUp(self):
        sys.path.insert(0, str(LOOKS_DIR.parent))
        self.addCleanup(sys.path.remove, str(LOOKS_DIR.parent))
        import installer_image
        import make_dark_theme
        import make_theme
        self.installer_image = installer_image
        self.make_dark_theme = make_dark_theme
        self.make_theme = make_theme

    def pictures_named(self, table):
        names = set()
        for value in table.values():
            if isinstance(value, dict):
                names |= self.pictures_named(value)
            elif isinstance(value, str) and value.startswith("images/music/"):
                names.add(value.removeprefix("images/music/").removesuffix(".png"))
        return names

    def test_every_named_picture_is_cut(self):
        music = tomllib.loads(self.make_theme.MUSIC_TABLE)["music"]
        self.assertLessEqual(self.pictures_named(music), set(self.make_theme.MUSIC_PICTURES))

    def test_itunes_files_are_taken_and_read_by_position(self):
        taken = self.installer_image.needed_files(LOOKS_DIR / "sea-lion")["Essentials"]
        for name in self.make_theme.ITUNES_NORMAL_FILES + self.make_theme.ITUNES_DOUBLE_FILES:
            path = f"{self.make_theme.ITUNES_RESOURCES}/{name}.rsrc"
            with self.subTest(path=path):
                self.assertIn(path, taken)
                self.assertIn(path, self.installer_image.DECODED_BY_POSITION)

    def test_the_dark_pictures_have_light_names(self):
        dark = self.make_dark_theme
        written = {name + suffix for name in dark.MUSIC_GLYPHS for suffix in dark.MUSIC_GLYPH_STATES}
        written |= set(dark.MUSIC_PICTURES) - set(dark.MUSIC_DARK_ONLY)
        # the -inactive glyphs are the dark theme's own addition
        self.assertLessEqual({name for name in written if not name.endswith("-inactive")},
                             set(self.make_theme.MUSIC_PICTURES))


class TestEnlarge(unittest.TestCase):
    """enlarge.py: the @2x pictures a look's own source does not have."""

    def setUp(self):
        sys.path.insert(0, str(LOOKS_DIR.parent))
        self.addCleanup(sys.path.remove, str(LOOKS_DIR.parent))
        import enlarge
        from PIL import Image
        self.enlarge, self.image = enlarge, Image

    def test_halved_again_it_is_nearly_the_picture_it_came_from(self):
        picture = self.image.new("RGBA", (12, 8), (0, 0, 0, 0))
        picture.paste((40, 90, 200, 255), (3, 2, 9, 6))
        larger = self.enlarge.doubled(picture)
        self.assertEqual(larger.size, (24, 16))

        def error(candidate):
            halved = candidate.resize(picture.size, self.image.BOX).getchannel("A").tobytes()
            return sum(abs(held - wanted) for held, wanted in zip(halved, picture.getchannel("A").tobytes(), strict=True))

        self.assertLess(error(larger), error(picture.resize((24, 16), self.image.BICUBIC)) / 2)

    def test_a_texture_still_joins_itself(self):
        stripes = self.image.new("RGBA", (4, 4), (255, 255, 255, 255))
        stripes.paste((200, 200, 200, 255), (0, 2, 4, 4))
        larger = self.enlarge.doubled(stripes, repeating=True)
        column = [larger.getpixel((3, y))[0] for y in range(8)]
        # Mirrored about the middle of each stripe, also across the edge.
        self.assertEqual(column[:4], column[:4][::-1])
        self.assertEqual(column[4:], column[4:][::-1])

    def test_a_real_double_size_picture_is_kept(self):
        with tempfile.TemporaryDirectory() as folder:
            self.image.new("RGBA", (4, 4)).save(Path(folder) / "a.png")
            self.image.new("RGBA", (4, 4)).save(Path(folder) / "b.png")
            self.image.new("RGBA", (8, 8), (1, 2, 3, 255)).save(Path(folder) / "a@2x.png")
            subprocess.run([sys.executable, str(LOOKS_DIR.parent / "enlarge.py"), folder], check=True, capture_output=True)
            self.assertEqual(sorted(path.name for path in Path(folder).iterdir()),
                             ["a.png", "a@2x.png", "b.png", "b@2x.png"])
            with self.image.open(Path(folder) / "a@2x.png") as kept:
                self.assertEqual(kept.getpixel((0, 0)), (1, 2, 3, 255))


class TestSeaLionIcons(unittest.TestCase):
    """make_icons.py reads only what the import takes from the installer, so
    every icon it names must be in needed-files.txt."""

    def setUp(self):
        sys.path.insert(0, str(LOOKS_DIR.parent))
        self.addCleanup(sys.path.remove, str(LOOKS_DIR.parent))
        import installer_image
        import make_icons
        self.make_icons = make_icons
        self.taken = {path for files in installer_image.needed_files(LOOKS_DIR / "sea-lion").values()
                      for path in files}

    def test_every_source_is_taken(self):
        icons = self.make_icons
        sources = [source for _, source in [*icons.ICONS.values(), *icons.SIDE_BAR_ICONS.values()]]
        for source in sources + icons.BUNDLES:
            with self.subTest(source=source):
                if source.endswith(".icns"):
                    self.assertIn(source if "/" in source else f"{icons.SYSTEM_ICONS}/{source}", self.taken)
                else:
                    # The icon's file name is in the Info.plist, which only the installer has.
                    self.assertIn(f"{source}/Contents/Info.plist", self.taken)
                    resources = f"{source}/Contents/Resources/"
                    self.assertTrue(any(path.startswith(resources) and path.endswith(".icns") for path in self.taken))


class TestThemeUpdates(unittest.TestCase):
    """The Theme Installer's updates.py: what imported themes get at login,
    and when a new import is offered."""

    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.folder)
        sys.path.insert(0, str(LOOKS_DIR.parent))
        self.addCleanup(sys.path.remove, str(LOOKS_DIR.parent))
        import updates
        self.updates = updates
        self.look = self.folder / "looks" / "lion"
        self.look.mkdir(parents=True)
        (self.look / "look.toml").write_text('themes = ["lion"]\n')
        self.themes = self.folder / "themes"
        (self.themes / "lion").mkdir(parents=True)

    def write_updates(self, text):
        (self.look / "updates.toml").write_text(text)

    def theme_text(self):
        return (self.themes / "lion" / "theme.toml").read_text()

    def test_settings_and_corrections_are_applied_once(self):
        self.write_updates('[[update]]\nrevision = 1\n'
                           '[update.settings."dock.grid"]\nshare = 0.8\n'
                           '[update.settings.fan]\nmost = 8\n'
                           '[[update.corrections]]\ntable = "dock.grid"\nkey = "width"\nwas = 96\nnow = 100\n')
        # From before revisions were kept; a comment after a header, too.
        (self.themes / "lion" / "theme.toml").write_text(
            '# made by hand\n[theme]\nname = "Lion"\n\n[dock.grid]  # the grid\nwidth = 96\n')

        self.assertEqual(self.updates.refresh(self.folder / "looks", self.themes), ["lion"])
        theme = tomllib.loads(self.theme_text())
        self.assertEqual(theme["dock"]["grid"], {"share": 0.8, "width": 100})
        self.assertEqual(theme["fan"], {"most": 8})
        self.assertEqual(theme["theme"]["updated_to"], 1)
        self.assertTrue(self.theme_text().startswith("# made by hand\n"))

        # What the user changes afterwards stays, even back to the old value.
        edited = self.theme_text().replace("width = 100", "width = 96").replace("share = 0.8\n", "")
        (self.themes / "lion" / "theme.toml").write_text(edited)
        self.assertEqual(self.updates.refresh(self.folder / "looks", self.themes), [])
        self.assertEqual(self.theme_text(), edited)

    def test_an_update_can_be_for_some_themes_only(self):
        (self.look / "look.toml").write_text('themes = ["lion", "lion-dark"]\n')
        (self.themes / "lion-dark").mkdir()
        self.write_updates('[[update]]\nrevision = 1\nthemes = ["lion"]\n[update.settings.window]\ncolor = "#ffffff"\n'
                           '[[update]]\nrevision = 2\nthemes = ["lion-dark"]\n[update.settings.window]\ncolor = "#202020"\n')
        for name in ("lion", "lion-dark"):
            (self.themes / name / "theme.toml").write_text('[theme]\nname = "Lion"\n')

        self.assertEqual(sorted(self.updates.refresh(self.folder / "looks", self.themes)), ["lion", "lion-dark"])
        light = tomllib.loads(self.theme_text())
        dark = tomllib.loads((self.themes / "lion-dark" / "theme.toml").read_text())
        self.assertEqual((light["window"]["color"], light["theme"]["updated_to"]), ("#ffffff", 2))
        self.assertEqual((dark["window"]["color"], dark["theme"]["updated_to"]), ("#202020", 2))

    def test_a_table_written_inline_is_left_alone(self):
        self.write_updates('[[update]]\nrevision = 1\n[update.settings."dock.grid"]\nshare = 0.8\n')
        old = '[theme]\nname = "Lion"\n[dock]\ngrid = { width = 96 }\n'
        (self.themes / "lion" / "theme.toml").write_text(old)
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(self.updates.refresh(self.folder / "looks", self.themes), [])
        self.assertEqual(self.theme_text(), old)

    def test_later_holds_until_an_update_brings_more(self):
        os.environ["XDG_CONFIG_HOME"] = str(self.folder / "config")
        self.addCleanup(os.environ.pop, "XDG_CONFIG_HOME")
        look = {"themes": ["lion"], "folder": self.look}
        (self.themes / "lion" / "theme.toml").write_text('[theme]\nname = "Lion"\n')
        self.write_updates('[[update]]\nrevision = 1\nimport_brings = ["An icon."]\n')
        self.assertTrue(self.updates.offers_import("lion", look, self.themes))

        self.updates.put_off({"lion": 1})
        self.assertFalse(self.updates.offers_import("lion", look, self.themes))
        # An update with settings only does not bring the offer back.
        self.write_updates('[[update]]\nrevision = 1\nimport_brings = ["An icon."]\n'
                           '[[update]]\nrevision = 2\n[update.settings.fan]\nmost = 8\n')
        self.assertFalse(self.updates.offers_import("lion", look, self.themes))
        # One that brings something new does.
        self.write_updates('[[update]]\nrevision = 1\nimport_brings = ["An icon."]\n'
                           '[[update]]\nrevision = 2\nimport_brings = ["A button."]\n')
        self.assertTrue(self.updates.offers_import("lion", look, self.themes))


class TestPointerSettings(SessionTestCase):
    def test_speed_and_acceleration_reach_the_compositor(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        lines = make_wayfire_config.input_section(
            {"input": {"mouse_speed": -0.5, "mouse_acceleration": False, "touchpad_acceleration": True}}, {})
        self.assertIn("mouse_cursor_speed = -0.5", lines)
        self.assertIn("mouse_accel_profile = flat", lines)
        self.assertIn("touchpad_accel_profile = adaptive", lines)
        self.assertFalse(any(line.startswith("touchpad_cursor_speed") for line in lines))
        more = make_wayfire_config.input_section({"input": {"mouse_scroll_speed": 2.5, "left_handed": True}}, {})
        self.assertIn("mouse_scroll_speed = 2.5", more)
        self.assertIn("left_handed_mode = true", more)
        with self.assertRaises(SystemExit):
            make_wayfire_config.input_section({"input": {"mouse_speed": 2}}, {})


class TestGtkSettingsFile(SessionTestCase):
    def test_x11_gtk_programs_get_the_font_and_pointer(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_app_theme
        finally:
            del sys.path[:2]
        theme = {"controls": {}, "fonts": {"interface": {"family": "Lucida Grande", "size": 13}},
                 "cursors": {"theme": "Aqua", "size": 32}}
        make_app_theme.write_gtk_settings(theme, self.home)
        written = (self.home / "xdg" / "gtk-3.0" / "settings.ini").read_text().splitlines()
        self.assertIn("gtk-font-name=Lucida Grande 9.75", written)
        self.assertIn("gtk-cursor-theme-name=Aqua", written)
        self.assertIn("gtk-cursor-theme-size=32", written)

    def test_gtk_csd_window_buttons_and_scaled_syntax(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_app_theme
        finally:
            del sys.path[:2]
        theme = {
            "controls": {"window_color": "#ededed", "text_color": "#000000"},
            "window": {
                "buttons": {
                    "size": [16, 16],
                    "spacing": 4,
                    "hover_together": True,
                    "close": {"normal": {"image": "images/close-normal.png"},
                              "hover": {"image": "images/close-hover.png"}},
                }
            },
        }
        for version in ("gtk-3.0", "gtk-4.0"):
            css, _ = make_app_theme.gtk_css(theme, self.home, version)
            with self.subTest(version=version):
                self.assertNotIn("!important", css)
                self.assertNotIn("image-set(", css)
                self.assertIn('-gtk-scaled(url("assets/close-normal.png")', css)
                self.assertIn("min-width: 16px;", css)
                if version == "gtk-4.0":
                    self.assertIn("border-spacing: 4px;", css)
                    self.assertIn("windowcontrols:hover > button.image-button.close", css)
                else:
                    self.assertIn("margin: 0 2px;", css)
                    self.assertIn("headerbar button.titlebutton.close:not(.appmenu)", css)


class TestGameSettings(SessionTestCase):
    def setUp(self):
        super().setUp()
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        self.make = make_wayfire_config

    def test_variable_refresh_rate_per_screen(self):
        screens = {"DP-1": {"vrr": "always"}, "DP-2": {"vrr": "games"}, "HDMI-A-1": {}}
        config = {"display": {"screens": screens}}
        with unittest.mock.patch.object(self.make, "connected_screens", return_value={}):
            sections = {section[0]: section for section in self.make.display_sections(config)}
        self.assertIn("vrr = true", sections["[output:DP-1]"])
        self.assertNotIn("vrr = true", sections["[output:DP-2]"])
        self.assertNotIn("vrr = true", sections["[output:HDMI-A-1]"])
        self.assertEqual(self.make.game_vrr_section(config), (["[game-vrr]", "screens = DP-2"], ["game-vrr"]))
        self.assertEqual(self.make.game_vrr_section({}), (None, []))
        with self.assertRaises(SystemExit):
            self.make.game_vrr_section({"display": {"screens": {"DP-1": {"vrr": "sometimes"}}}})

    def test_screens_can_be_turned_off(self):
        config = {"display": {"screens": {"HDMI-A-1": {"enabled": False}}}}
        self.assertEqual(self.make.screens_off(config, ["eDP-1", "HDMI-A-1"]), {"HDMI-A-1"})
        # One screen always stays on.
        self.assertEqual(self.make.screens_off(config, ["HDMI-A-1"]), set())
        lid = {"power": {"lid_turns_off_screen": True}}
        with unittest.mock.patch.object(self.make, "lid_is_closed", return_value=True):
            self.assertEqual(self.make.screens_off(lid, ["eDP-1", "HDMI-A-1"]), {"eDP-1"})
            self.assertEqual(self.make.screens_off(lid, ["eDP-1"]), set())
            # Shut lid, external turned off by hand: the external one stays off.
            both = {**lid, **config}
            self.assertEqual(self.make.screens_off(both, ["eDP-1", "HDMI-A-1"]), {"HDMI-A-1"})
        with unittest.mock.patch.object(self.make, "lid_is_closed", return_value=False):
            self.assertEqual(self.make.screens_off(lid, ["eDP-1", "HDMI-A-1"]), set())
        screens = {"eDP-1": {"width": 1920, "height": 1080, "dpi": None, "sizes": {"1920x1080"}},
                   "HDMI-A-1": {"width": 1920, "height": 1080, "dpi": None, "sizes": {"1920x1080"}}}
        with unittest.mock.patch.object(self.make, "connected_screens", return_value=screens):
            sections = {section[0]: section for section in self.make.display_sections(config)}
        self.assertEqual(sections["[output:HDMI-A-1]"], ["[output:HDMI-A-1]", "mode = off"])
        self.assertNotIn("mode = off", sections["[output:eDP-1]"])
        # While the compositor shows only eDP-1 (HDMI-A-1 turned off), turning
        # HDMI-A-1 on again writes it on; a connector the compositor never
        # shows (a nested session's host screen) is no screen of ours.
        shown = {"eDP-1": {"width": 1920, "height": 1080}}
        with unittest.mock.patch.object(self.make, "connected_screens", return_value=screens), \
                unittest.mock.patch.object(self.make, "screen_modes", return_value=shown):
            on_again = {section[0]: section for section in self.make.display_sections({})}
            hidden_host = self.make.display_sections({"display": {"screens": {"eDP-1": {"enabled": False}}}})
        self.assertNotIn("mode = off", on_again["[output:HDMI-A-1]"])
        # eDP-1 is the only one shown, so it stays on.
        self.assertNotIn(["[output:eDP-1]", "mode = off"], hidden_host)

    def test_quit_can_close_the_whole_program(self):
        config = {"shortcuts": {"close_window": "<super> KEY_Q"}, "window": {"quit_closes_app": True}}
        self.assertEqual(self.make.with_quit_closing_app(config)["shortcuts"],
                         {"quit_app": "<super> KEY_Q", "close_window": ""})
        # Wayfire's own close key ("<super> KEY_Q | <alt> KEY_F4") must not come back.
        keys = self.make.compositor_key_sections(self.make.with_quit_closing_app(config))
        self.assertIn("close_top_view = none", keys["core"])
        own_key = {"shortcuts": {"close_window": "KEY_W", "quit_app": "KEY_Q"}, "window": {"quit_closes_app": True}}
        self.assertEqual(self.make.with_quit_closing_app(own_key)["shortcuts"], own_key["shortcuts"])
        off = {"shortcuts": {"close_window": "<super> KEY_Q"}}
        self.assertEqual(self.make.with_quit_closing_app(off)["shortcuts"], off["shortcuts"])
        command = self.make.shortcut_section(self.make.with_quit_closing_app(config), {})
        self.assertIn("binding_quit_app = <super> KEY_Q", command)

    def test_shake_sensitivity(self):
        self.assertEqual(self.make.shake_to_find_section({}), ["[shake-to-find]", "sensitivity = 3"])
        self.assertEqual(self.make.shake_to_find_section({"input": {"shake_sensitivity": 5}})[1], "sensitivity = 5")
        with self.assertRaises(SystemExit):
            self.make.shake_to_find_section({"input": {"shake_sensitivity": 9}})

    def test_x11_primary_and_middle_click_paste(self):
        self.assertEqual(self.make.x11_windows_section({}),
                         ["[x11-windows]", "games = true", "moves_need_button = true"])
        self.assertEqual(self.make.x11_windows_section({"window": {"borderless_full_screen": False}})[1],
                         "games = false")
        self.assertEqual(self.make.x11_windows_section({"window": {"x11_moves_need_button": False}})[2],
                         "moves_need_button = false")
        self.assertEqual(self.make.x11_settings_section({}),
                         ["[x11-settings]", "primary_screen = true", "dpi = false"])
        sharp = {"display": {"x11_primary": False, "sharp_x11": True}}
        self.assertEqual(self.make.x11_settings_section(sharp),
                         ["[x11-settings]", "primary_screen = false", "dpi = true"])
        self.assertIn("force_xwayland_scaling = true", self.make.workarounds_section(sharp))
        self.assertIn("force_xwayland_scaling = false", self.make.workarounds_section({}))
        self.assertIn("disable_primary_selection = false", self.make.workarounds_section({}))
        self.assertIn("disable_primary_selection = true",
                      self.make.workarounds_section({"input": {"middle_click_paste": False}}))
        with self.assertRaises(SystemExit):
            self.make.workarounds_section({"input": {"middle_click_paste": "no"}})

    def test_shake_to_find_loads_its_plugin_only_when_asked(self):
        self.assertEqual(self.make.shake_to_find_plugins({}), [])
        self.assertEqual(self.make.shake_to_find_plugins({"input": {"shake_to_find": True}}), ["shake-to-find"])
        with self.assertRaises(SystemExit):
            self.make.shake_to_find_plugins({"input": {"shake_to_find": "yes"}})


class TestGameKeys(SessionTestCase):
    def test_bare_function_keys_are_let_through_but_not_full_screens(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        section = make_wayfire_config.game_keys_section({
            "shortcuts": {
                "window_overview": "KEY_F3 | KEY_SCALE | <ctrl> KEY_UP",
                "show_desktop": "<super> KEY_F11",
                "app_grid": "KEY_F4",
                "fullscreen_window": "KEY_F11",
                "lock": "",
            },
            "commands": {"terminal": {"key": "KEY_F12", "run": ["foot"]}, "gone": None},
        })
        self.assertEqual(section, ["[game-keys]", "keys = KEY_F3 KEY_F4 KEY_F12",
                                   "programs = steam_app_* Minecraft*", "all_x11 = false"])
        own = make_wayfire_config.game_keys_section({"game_keys": {"games": ["osu!"], "all_x11": True}})
        self.assertEqual(own[2:], ["programs = osu!", "all_x11 = true"])
        with self.assertRaises(SystemExit):
            make_wayfire_config.game_keys_section({"game_keys": {"games": "steam_app_*"}})


class TestShellBlur(SessionTestCase):
    def setUp(self):
        super().setUp()
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
            self.generator = make_wayfire_config
        finally:
            del sys.path[:2]

    # The menu bar's translucency checkbox, and the Desktop pane's blur
    # checkboxes (blur.menu_bar and blur.dock_shelf).
    SWITCHED_ON = {"panel": {"translucent_menu_bar": True}}
    WANTED = {"menu_bar": True, "dock_shelf": True}

    def matcher(self, config, theme=None):
        section, plugins = self.generator.blur_section(config, theme or {})
        self.assertEqual(plugins, ["blur"] if section else [])
        return next((line for line in section if line.startswith("blur_by_default")), "")

    def test_blur_is_opt_in_and_targets_only_selected_shell_surfaces(self):
        self.assertEqual(self.generator.blur_section({}, {}), ([], []))
        for enabled, expected in (({"panel": True}, ['desktop-panel']),
                                  ({"dock": True}, ['mavernix-dock']),
                                  ({"panel": True, "dock": True}, ['desktop-panel', 'mavernix-dock'])):
            with self.subTest(enabled=enabled):
                section, plugins = self.generator.blur_section(
                    {"blur": {**enabled, **self.WANTED}, **self.SWITCHED_ON}, {})
                self.assertEqual(plugins, ["blur"])
                matcher = next(line for line in section if line.startswith("blur_by_default"))
                self.assertEqual(matcher, "blur_by_default = " + " | ".join(f'app_id is "{name}"' for name in expected))
                self.assertNotIn("toplevel", matcher)
                self.assertIn("toggle = none", section)
        self.assertEqual(self.generator.blur_section(
            {"blur": {"panel": False, **self.WANTED}, **self.SWITCHED_ON}, {"blur": {"panel": True}}), ([], []))

    def test_older_imports_blur_nothing_until_a_checkbox_is_on(self):
        # Sea Lion imports before 0.5.8 wrote panel = true and dock = true.
        older = {"blur": {"panel": True, "dock": True}}
        self.assertEqual(self.generator.blur_section(older, {}), ([], []))
        self.assertEqual(self.generator.blur_section({**older, **self.SWITCHED_ON}, {}), ([], []))

    def test_opaque_menu_bar_does_not_disable_dock_blur(self):
        matcher = self.matcher({"blur": {"panel": True, "dock": True, **self.WANTED},
                                "panel": {"translucent_menu_bar": False}})
        self.assertEqual(matcher, 'blur_by_default = app_id is "mavernix-dock"')

    def test_menu_bar_blur_is_independent_and_optional(self):
        for translucent, blurred, expected in ((True, False, False), (True, True, True),
                                                (False, True, False), (False, False, False)):
            with self.subTest(translucent=translucent, blurred=blurred):
                matcher = self.matcher({"panel": {"translucent_menu_bar": translucent},
                                        "blur": {"panel": True, "dock": True,
                                                 "menu_bar": blurred, "dock_shelf": True}})
                self.assertEqual('desktop-panel' in matcher, expected)
                self.assertIn('mavernix-dock', matcher)

    def test_dock_blur_is_its_own_checkbox(self):
        for wanted, expected in ((False, False), (True, True)):
            with self.subTest(wanted=wanted):
                matcher = self.matcher({"blur": {"dock": True, "dock_shelf": wanted}})
                self.assertEqual('mavernix-dock' in matcher, expected)

    def test_reflective_shelf_gets_dock_blur(self):
        config = {"dock": {"window_reflections": True}, "blur": {"dock": True, "dock_shelf": True}}
        lines, _ = self.generator.blur_section(config, {})
        self.assertIn('blur_by_default = app_id is "mavernix-dock-shelf"', lines)

    def test_strength_values_are_validated(self):
        for key, value in (("method", "bad"), ("iterations", -1), ("iterations", 2.5),
                           ("degrade", 0), ("saturation", 4), ("offset", float("nan"))):
            with self.subTest(key=key, value=value), self.assertRaises(SystemExit):
                self.generator.blur_section({"blur": {"panel": True, key: value, **self.WANTED}, **self.SWITCHED_ON}, {})

    def test_overlay_blur_is_opt_in(self):
        self.assertEqual(self.generator.blur_section({}, {"blur": {"overlays": False}}), ([], []))
        lines, plugins = self.generator.blur_section({}, {"blur": {"overlays": True}})
        self.assertEqual(plugins, ["blur"])
        matcher = next(line for line in lines if line.startswith("blur_by_default"))
        for surface in ("desktop-menu", "desktop-search", "desktop-volume-display",
                        "desktop-notifications", "desktop-banner", "desktop-folder",
                        "desktop-program-switcher"):
            self.assertIn(f'app_id is "{surface}"', matcher)

    def test_sidebar_blur_is_opt_in(self):
        self.assertEqual(self.generator.blur_section({}, {"blur": {"sidebars": False}}), ([], []))
        lines, plugins = self.generator.blur_section({}, {"blur": {"overlays": True, "sidebars": False}})
        self.assertEqual(plugins, ["blur"])
        matcher = next(line for line in lines if line.startswith("blur_by_default"))
        self.assertNotIn('app_id is "mavernix-finder"', matcher)
        lines, plugins = self.generator.blur_section({}, {"blur": {"sidebars": True}})
        self.assertEqual(plugins, ["blur"])
        matcher = next(line for line in lines if line.startswith("blur_by_default"))
        for surface in ("mavernix-finder", "mavernix-mail", "mavernix-notes",
                        "mavernix-itunes", "mavernix-preview", "mavernix-font-book",
                        "mavernix-ical", "mavernix-app-store"):
            self.assertIn(f'app_id is "{surface}"', matcher)

    def test_mojave_blur_avoids_full_res_passes(self):
        mojave_blur = tomllib.loads((LOOKS_DIR / "mojave" / "mojave.toml").read_text())["blur"]
        self.assertGreaterEqual(mojave_blur["degrade"], 2)
        self.assertLessEqual(mojave_blur["iterations"], 2)

    def test_folder_overlay_does_not_blur_kept_made_fullscreen_surface(self):
        qml_dir = SESSION_SOURCE_DIR.parent / "shell"
        folder_overlay = (qml_dir / "FolderOverlay.qml").read_text()
        ns_pos = folder_overlay.index('WlrLayershell.namespace: "desktop-folder"')
        kept_pos = folder_overlay.index("keptMade")
        # The root full-screen window keeps keptMade; desktop-folder must live on gridWindow below it.
        self.assertLess(kept_pos, ns_pos)
        grid_block = folder_overlay[ns_pos:ns_pos + 400]
        self.assertIn('visible: overlay.showing && overlay.view === "grid"', grid_block)
        self.assertNotIn("keptMade", grid_block)


class TestKdeColours(SessionTestCase):
    def test_kvantum_color_converts_rrggbbaa_to_qt_order(self):
        import make_app_theme
        self.assertEqual(make_app_theme.kvantum_color("#323232ff"), "#323232")
        self.assertEqual(make_app_theme.kvantum_color("#ffffff19"), "#19ffffff")
        self.assertEqual(make_app_theme.kvantum_color("#0a84ff"), "#0a84ff")
    def test_default_scheme_is_the_themes(self):
        # A KDE program set to "Default" takes Breeze's scheme by its file
        # name; the session's own copy of that name must hold the theme's.
        output = self.home / "app-theme"
        self.run_script("make_app_theme.py", THEMES_DIR / "plain", output)
        schemes = output / "share" / "color-schemes"

        def colours(path):
            scheme = configparser.ConfigParser(interpolation=None, strict=False)
            scheme.optionxform = str
            scheme.read(path)
            return {name: dict(scheme[name]) for name in scheme.sections() if name.startswith("Colors:")}

        theme = colours(schemes / "DesktopTheme.colors")
        self.assertIn("Colors:View", theme)
        for name in ("BreezeLight", "BreezeDark"):
            with self.subTest(scheme=name):
                self.assertEqual(colours(schemes / f"{name}.colors"), theme)

    def test_the_picked_icon_theme_is_locked_over_plasmas(self):
        # Unlocked, a Plasma user's ~/.config/kdeglobals wins and KDE programs
        # alone show Plasma's icons.
        icons = self.home / "data-dir" / "icons" / "Papirus"
        icons.mkdir(parents=True)
        (icons / "index.theme").write_text("[Icon Theme]\nName=Papirus\n")
        self.environment["XDG_DATA_DIRS"] = str(self.home / "data-dir")
        output = self.home / "app-theme"
        self.run_script("make_app_theme.py", THEMES_DIR / "plain", output, "--icon-theme", "Papirus")
        written = (output / "xdg" / "kdeglobals").read_text().splitlines()
        self.assertEqual(written[:2], ["[Icons][$i]", "Theme=Papirus"])
        self.assertIn("gtk-icon-theme-name=Papirus",
                      (output / "xdg" / "gtk-3.0" / "settings.ini").read_text().splitlines())


class TestTellCompositor(unittest.TestCase):
    """tell_compositor.py: a changed settings file, over the control socket."""

    def changes(self, before, now):
        script = textwrap.dedent("""
            import json, sys
            sys.path.insert(0, sys.argv[1])
            from tell_compositor import changes, read_settings
            print(json.dumps(changes(read_settings(sys.argv[2]), read_settings(sys.argv[3]))))
        """)
        with tempfile.TemporaryDirectory() as folder:
            files = [Path(folder) / "before.ini", Path(folder) / "now.ini"]
            for file, text in zip(files, (before, now)):
                file.write_text(text)
            return json.loads(subprocess.run([sys.executable, "-c", script, str(SESSION_SOURCE_DIR), *map(str, files)],
                                             check=True, capture_output=True, text=True).stdout)

    def test_only_what_changed_is_told(self):
        self.assertEqual(self.changes("[move]\nsnap = true\nsize = 3\n[keys]\nleft = A\n",
                                      "[move]\nsnap = false\nsize = 3\n[output:X]\nscale = 2\n"),
                         {"move/snap": "false", "keys/left": None})

    def test_shortcuts_are_told_as_one_list(self):
        lock = "binding_lock = L\ncommand_lock = run lock = now\n"
        self.assertEqual(self.changes("[command]\n" + lock + "binding_grid = G\ncommand_grid = grid\n",
                                      "[command]\n" + lock),
                         {"command/bindings": {"lock": {"command": "run lock = now", "binding": "L"}}})


class TestLogGuard(unittest.TestCase):
    """The shell's log keeps repeated lines short, and a shell stuck saying
    one line over and over is ended so keep-running starts it again."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.log = Path(self.folder.name) / "login.log"
        self.pid_file = Path(self.folder.name) / "shell.pid"

    def guard(self, text):
        subprocess.run([sys.executable, SESSION_SOURCE_DIR / "log_guard.py", self.log, self.pid_file],
                       input=text.encode(), check=True, timeout=30)
        return self.log.read_text()

    def test_repeated_lines_are_counted(self):
        log = self.guard("starting\n" + "same\n" * 4 + "done\n")
        self.assertEqual(log, "starting\nsame\nlog_guard: the line above came 3 more times\ndone\n")

    def test_count_comes_at_the_end_too(self):
        log = self.guard("same\n" * 3)
        self.assertEqual(log, "same\nlog_guard: the line above came 2 more times\n")

    def start_fake_shell(self):
        # A stand-in shell whose process name (/proc/<pid>/comm) is "qs". Do
        # not copy `sleep`: Ubuntu 26.04 ships multi-call uutils coreutils,
        # which rejects argv[0] == "qs".
        shell_program = Path(self.folder.name) / "qs"
        shell_program.write_text(f"#!{sys.executable}\nimport time\ntime.sleep(60)\n")
        shell_program.chmod(0o755)
        shell = subprocess.Popen([shell_program])
        self.addCleanup(shell.kill)
        return shell

    def test_stuck_shell_is_ended(self):
        shell = self.start_fake_shell()
        self.pid_file.write_text(f"{shell.pid}\n")
        log = self.guard("Invalid socket 285\n" * 6000)
        self.assertEqual(shell.wait(timeout=10), -15)
        self.assertIn("seems stuck; starting it again", log)
        self.assertLess(len(log), 1000)

    def test_stuck_shell_saying_two_things_is_ended(self):
        shell = self.start_fake_shell()
        self.pid_file.write_text(f"{shell.pid}\n")
        log = self.guard("Invalid socket 285\nInvalid socket 286\n" * 3000)
        self.assertEqual(shell.wait(timeout=10), -15)
        self.assertIn("seems stuck; starting it again", log)

    def test_other_program_is_left_alone(self):
        other = subprocess.Popen(["sleep", "60"])
        self.addCleanup(other.kill)
        self.pid_file.write_text(f"{other.pid}\n")
        self.guard("Invalid socket 285\n" * 6000)
        self.assertIsNone(other.poll())



class TestStartProgram(unittest.TestCase):
    """bin/mavernix-start-program, which starts programs as their own services."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.script = SESSION_SOURCE_DIR / "bin" / "mavernix-start-program"

    def tearDown(self):
        self.folder.cleanup()

    def run_it(self, note, *arguments):
        settings = Path(self.folder.name) / "shell.json"
        settings.write_text(json.dumps({"config": {"session": {"note_program_ends": note}}}))
        return subprocess.run([sys.executable, str(self.script), *arguments], capture_output=True, text=True,
                              env={**os.environ, "DESKTOP_SHELL_SETTINGS": str(settings)})

    def test_switched_off_it_runs_the_program_itself(self):
        result = self.run_it(False, "echo", "echo", "started")
        self.assertEqual((result.returncode, result.stdout), (0, "started\n"))

    def test_it_starts_in_the_entrys_folder(self):
        result = self.run_it(False, "--in", self.folder.name, "pwd", "pwd")
        self.assertEqual(result.stdout.strip(), str(Path(self.folder.name).resolve()))

    def test_ids_are_escaped_for_unit_names(self):
        loader = importlib.machinery.SourceFileLoader("start_program", str(self.script))
        module = importlib.util.module_from_spec(importlib.util.spec_from_loader(loader.name, loader))
        loader.exec_module(module)
        self.assertEqual(module.unit_part("org.kde.dolphin"), "org.kde.dolphin")
        self.assertEqual(module.unit_part("google-chrome"), "google\\x2dchrome")
        self.assertEqual(module.how_long(7500), "2 h 5 min")
        self.assertEqual(module.exec_word('my$app "50%" \\'), '"my$$app \\"50%%\\" \\\\"')


class TestMojaveTheme(SessionTestCase):
    """macOS 10.14 Mojave theme generation, archive decoders, and schema checks."""

    def test_apple_lzfse_decodes_raw_and_lzvn(self):
        sys.path.insert(0, str(LOOKS_DIR.parent))
        self.addCleanup(sys.path.remove, str(LOOKS_DIR.parent))
        import apple_lzfse

        payload = b"Mojave-CoreUI-Test"
        # bvx- uncompressed block (magic, raw_size u32, raw_bytes, bvx$)
        raw_stream = b"bvx-" + len(payload).to_bytes(4, "little") + payload + b"bvx$"
        self.assertEqual(apple_lzfse.decode(raw_stream), payload)

        # bvxn LZVN block: sml_l literals (0xE1..0xEF), lrg_m repeat match (0xF0 + len-16), and sml_m (0xF1..0xFF).
        # Build "AppleMojave!AAAA" + 20x 'A' using sml_l + sml_d(dist=1, len=4) + lrg_m(len=16) + eos
        short = b"AppleMojave!"
        lzvn_body = bytes([0xE0 | len(short)]) + short + b"\x48\x01A" + b"\xf0\x00" + b"\x06"
        expected = short + (b"A" * (1 + 4 + 16))
        lzvn_stream = b"bvxn" + len(expected).to_bytes(4, "little") + len(lzvn_body).to_bytes(4, "little") + lzvn_body + b"bvx$"
        self.assertEqual(apple_lzfse.decode(lzvn_stream), expected)

    def test_pbzx_streaming_mixed_chunks(self):
        import io
        import lzma

        sys.path.insert(0, str(LOOKS_DIR.parent))
        self.addCleanup(sys.path.remove, str(LOOKS_DIR.parent))
        import installer_image

        part1 = b"chunk-one-xz-" * 20
        part2 = b"chunk-two-raw-" * 10
        comp1 = lzma.compress(part1)
        pbzx_bytes = (
            b"pbzx"
            + (0).to_bytes(8, "big")
            + (0).to_bytes(8, "big") + len(comp1).to_bytes(8, "big") + comp1
            + (0).to_bytes(8, "big") + len(part2).to_bytes(8, "big") + part2
            + (0).to_bytes(8, "big") + (0).to_bytes(8, "big")
        )
        src = io.BytesIO(pbzx_bytes)
        first = src.read(64)
        out = io.BytesIO()

        class SilentReport:
            def fraction(self, _value):
                pass

        installer_image._stream_pbzx(first, src, out, len(pbzx_bytes), SilentReport())
        self.assertEqual(out.getvalue(), part1 + part2)

    def test_identify_distinguishes_sea_lion_and_mojave(self):
        sys.path.insert(0, str(LOOKS_DIR.parent))
        self.addCleanup(sys.path.remove, str(LOOKS_DIR.parent))
        import import_theme
        import installer_image

        listings = {
            # A disc for PCs and Macs: the Mac's volume is one file in its list.
            "disc.iso": [
                installer_image.Member("Boot Camp/setup.exe", 1),
                installer_image.Member("Mac_OS_X.hfs", 6000, installer_image.HYBRID_DISC_TYPE),
            ],
            "mavericks.dmg": [
                installer_image.Member("BaseSystem.dmg", 10),
                installer_image.Member("Packages/Essentials.pkg", 20),
            ],
            "mojave-esd.dmg": [
                installer_image.Member("Packages/Core.pkg", 30),
            ],
            "Install-Mojave.iso": [
                installer_image.Member("Install macOS Mojave.app/Contents/SharedSupport/InstallESD.dmg", 40),
            ],
            "not-macos.iso": [
                installer_image.Member("README.txt", 5),
            ],
        }

        def fake_list(path):
            return listings[Path(path).name]

        dummy_dir = Path(self.folder.name) / "imgs"
        dummy_dir.mkdir(exist_ok=True)
        for name in listings:
            (dummy_dir / name).write_bytes(b"stub")

        self.assertEqual(import_theme.identify(dummy_dir / "mavericks.dmg", list_image=fake_list), "sea-lion")
        self.assertEqual(import_theme.identify(dummy_dir / "mojave-esd.dmg", list_image=fake_list), "mojave")
        self.assertEqual(import_theme.identify(dummy_dir / "Install-Mojave.iso", list_image=fake_list), "mojave")
        self.assertEqual(import_theme.identify(dummy_dir / "disc.iso", list_image=fake_list), "snow-leopard")
        with self.assertRaises(installer_image.InstallerProblem):
            import_theme.identify(dummy_dir / "not-macos.iso", list_image=fake_list)

    def test_every_looks_recipe_can_be_carried_out(self):
        for look_file in sorted(LOOKS_DIR.glob("*/look.toml")):
            look = tomllib.loads(look_file.read_text())
            needed = [line.split("\t")[2] for line in (look_file.parent / "needed-files.txt").read_text().splitlines()
                      if line.count("\t") == 2]
            for step in look["decode"] + look["make"]:
                self.assertTrue(any((folder / step["tool"]).is_file() for folder in (look_file.parent, LOOKS_DIR.parent)),
                                step["tool"])
            for step in look["decode"]:
                self.assertTrue(any(fnmatch.fnmatch(step["file"], pattern) for pattern in needed), step["file"])
            self.assertLessEqual({step["stage"] for step in look["make"]},
                                 {"theme", "icons", "cursors", "sounds", "dark", "double-size"})

    def test_a_look_can_bring_its_own_tool(self):
        sys.path.insert(0, str(LOOKS_DIR.parent))
        self.addCleanup(sys.path.remove, str(LOOKS_DIR.parent))
        import import_theme

        class Silent:
            def __getattr__(self, name):
                return lambda *arguments, **named: None

        base = Path(self.folder.name) / "own"
        for name in ("look", "root", "work", "themes"):
            (base / name).mkdir(parents=True)
        (base / "root/art.bin").write_text("art")
        # It finds the shared tools, and its own come first.
        (base / "look/make_theme.py").write_text(
            "import sys, installer_image, pathlib\npathlib.Path(sys.argv[2]).write_text(sys.argv[1] + sys.argv[3])\n")
        step = {"what": "x", "tool": "make_theme.py"}
        look = {"name": "Own", "source": "a disc", "folder": base / "look", "must_have": [["none", "art.bin"]],
                "decode": [{**step, "file": "missing.bin", "into": "{work}/a", "optional": True}],
                "make": [{**step, "stage": "theme", "arguments": ["--flag", "{themes}/own", "{work}"]}]}
        import_theme.run_steps(look, base / "root", base / "work", base / "themes", Silent())
        self.assertEqual((base / "themes/own").read_text(), "--flag" + str(base / "work"))
        with self.assertRaises(import_theme.InstallerProblem):
            import_theme.run_steps({**look, "must_have": [["none"]]}, base / "root", base / "work", base / "themes", Silent())

    def test_generated_mojave_themes_pass_check_theme(self):
        from PIL import Image

        work = Path(self.folder.name) / "mojave-work"
        root = work / "root"
        (root / "Library/Desktop Pictures").mkdir(parents=True)
        (root / "System/Library/Fonts").mkdir(parents=True)
        (root / "System/Library/Sounds").mkdir(parents=True)
        (root / "System/Library/CoreServices/CoreTypes.bundle/Contents/Resources").mkdir(parents=True)

        # Synthetic wallpaper + alert sound (only testing theme generator output + schema)
        Image.new("RGB", (64, 36), (180, 200, 220)).save(root / "Library/Desktop Pictures/Mojave.jpg")
        Image.new("RGBA", (12, 12), (255, 95, 87, 255)).save(
            root / "System/Library/CoreServices/CoreTypes.bundle/Contents/Resources/TrashIcon.png"
        )
        for car_dir in ("system-appearance", "dark-appearance"):
            d = work / "artwork" / car_dir / "assets"
            d.mkdir(parents=True)
            Image.new("RGBA", (12, 12), (255, 95, 87, 255)).save(d / "close.png")
            (work / "artwork" / car_dir / "index.json").write_text(json.dumps([{
                "name": "close", "source_name": "titlebar_close",
                "width": 12, "height": 12, "scale": 1,
                "theme_state": 0, "theme_presentation_state": 0,
                "file": "assets/close.png",
            }]))
            (work / "artwork" / car_dir / "colors.json").write_text(json.dumps({
                "controlAccentColor": "#0a60ff",
                "windowBackgroundColor": "#ececec" if car_dir == "system-appearance" else "#323232",
            }))

        light_out = Path(self.folder.name) / "themes" / "mojave"
        dark_out = Path(self.folder.name) / "themes" / "mojave-dark"
        backend = LOOKS_DIR.parent
        subprocess.run([sys.executable, str(backend / "make_mojave_theme.py"), str(work), str(light_out),
                        "--variant", "light"], check=True)
        subprocess.run([sys.executable, str(backend / "make_mojave_theme.py"), str(work), str(dark_out),
                        "--variant", "dark", "--light-theme", str(light_out)], check=True)

        for out in (light_out, dark_out):
            with self.subTest(theme=out.name):
                check = self.run_script("check_theme.py", out, may_fail=True)
                self.assertEqual((check.returncode, check.stdout, check.stderr), (0, "", ""))

        light_cfg = tomllib.loads((light_out / "theme.toml").read_text())
        dark_cfg = tomllib.loads((dark_out / "theme.toml").read_text())
        self.assertEqual(light_cfg["animation"]["notification_list"]["kind"], "slide")
        self.assertEqual(dark_cfg["animation"]["notification_list"]["kind"], "slide")
        self.assertEqual(light_cfg["dock"]["shelf"]["shape"], "box")
        self.assertEqual(dark_cfg["dock"]["shelf"]["shape"], "box")
        self.assertTrue(light_cfg["dock"]["shelf"]["flat_bottom"])
        for cfg in (light_cfg, dark_cfg):
            self.assertEqual(cfg["search"]["placement"], "centered")
            self.assertEqual(cfg["search"]["headings"], "above")
            self.assertEqual(cfg["search"]["header_background"], {"color": "#00000000"})
            self.assertEqual(cfg["search"]["box"]["corner_radius"], 12)
        self.assertEqual(light_cfg["dock"]["shelf"]["background"]["radius"], 5)
        for cfg in (light_cfg, dark_cfg):
            self.assertIsInstance(cfg["dock"]["base"], list)
            self.assertIsInstance(cfg["dock"]["end_padding"], list)
            self.assertIsInstance(cfg["dock"]["magnification_ramp_ms"], list)
            self.assertLessEqual(cfg["dock"]["magnification_reach"], 10)
        self.assertEqual(light_cfg["controls"]["kvantum_base"], "KvMojaveLight")
        self.assertEqual(dark_cfg["controls"]["kvantum_base"], "KvMojave")
        self.assertTrue(dark_cfg["controls"]["dark"])
        self.assertEqual(light_cfg["controls"]["tool_button"]["slice"], [5, 5, 5, 5])
        for cfg in (light_cfg, dark_cfg):
            self.assertRegex(cfg["controls"]["window_color"], r"^#[0-9a-f]{6}$")
            self.assertRegex(cfg["controls"]["text_color"], r"^#[0-9a-f]{6}$")
            self.assertRegex(cfg["controls"]["highlight_color"], r"^#[0-9a-f]{6}$")
            self.assertRegex(cfg["settings"]["overview"]["stripe"], r"^#[0-9a-f]{6}$")
            for line_c in cfg["settings"]["overview"]["line_colors"]:
                self.assertRegex(line_c, r"^#[0-9a-f]{6}$")
            ov = cfg["window_overview"]
            self.assertEqual(ov["stage_scale"], 1.0)
            self.assertEqual(ov["stage_top_share"], 0.0)
            self.assertGreater(ov["stage_blur"], 0)
            self.assertIn("stage_veil", ov)
            self.assertIn("background", ov["strip"])
            self.assertIs(ov["close_button"], False)
            self.assertEqual(ov["selection"]["border"]["color"], "#2e8bf7eb")
            self.assertEqual(ov["selection_reach"], 4)
            self.assertEqual(ov["hover_label"]["background"]["radius"], 5)
            self.assertEqual(cfg["notifications"]["banner"]["heights"], [52, 58, 70])
            self.assertEqual(cfg["panel"]["height"], 24)
            self.assertEqual(len(cfg["panel"]["separator"]), 1)
            self.assertNotEqual(cfg["window"]["frame"]["rim"][0][1:7], "ffffff")
            self.assertEqual(cfg["dock"]["end_padding"], [0.0, 4])
            self.assertEqual(cfg["dock"]["base"], [0.0, 6])
            self.assertEqual(cfg["dock"]["headroom"], 1)
            self.assertEqual(cfg["volume_display"]["segments"]["width"], 9)
            self.assertIn("track_color", cfg["volume_display"]["segments"])
            self.assertEqual(cfg["lock"]["backdrop_veil"], {"color": "#00000000"})
            self.assertEqual(cfg["lock"]["box"]["fill"], {"color": "#00000000"})
            self.assertEqual(cfg["dock"]["shelf"]["height_above_base"], [1.0, 2])
            self.assertEqual(cfg["dock"]["indicator"]["center_height"], 3)

        # Look desktop configs validate via mojave.toml + mojave-dark.toml
        look_mojave = tomllib.loads((LOOKS_DIR / "mojave" / "mojave.toml").read_text())
        look_dark = tomllib.loads((LOOKS_DIR / "mojave" / "mojave-dark.toml").read_text())
        look_sealion = tomllib.loads((LOOKS_DIR / "sea-lion" / "sea-lion.toml").read_text())
        self.assertEqual(look_mojave["theme"], "mojave")
        self.assertEqual(look_dark["based_on"], "mojave")
        self.assertEqual(look_dark["theme"], "mojave-dark")
        self.assertIs(look_mojave["window_overview"]["show_group_icons"], False)
        self.assertIsNot(look_sealion["window_overview"].get("show_group_icons"), False)

        # Every control 1x/@2x slice leaves positive middle crop box for make_app_theme.cut_middles.
        for cfg, td in ((light_cfg, light_out), (dark_cfg, dark_out)):
            for sec, img_k, sl_k in (
                ("button", "normal", "slice"),
                ("text_field", "normal", "slice"),
                ("progress_bar", "track", "track_slice"),
                ("tabs", "normal", "slice"),
                ("tabs", "pane", "pane_slice"),
                ("popup_button", "normal", "slice"),
                ("tool_button", "normal", "slice"),
                ("slider", "track", "track_slice"),
            ):
                top, right, bottom, left = cfg["controls"][sec][sl_k]
                p1 = td / cfg["controls"][sec][img_k]
                p2 = p1.parent / f"{p1.stem}@2x{p1.suffix}"
                for d, p in ((1, p1), (2, p2)):
                    with Image.open(p) as im:
                        w, h = im.size
                    self.assertGreater(w - right * d, left * d)
                    self.assertGreater(h - bottom * d, top * d)
                with Image.open(p1) as im1, Image.open(p2) as im2:
                    self.assertEqual(im2.size, (im1.width * 2, im1.height * 2))

            app_out = Path(self.folder.name) / f"app-theme-{td.name}"
            self.run_script("make_app_theme.py", td, app_out)
            self.assertTrue((app_out / "share/themes/DesktopTheme/gtk-3.0/gtk.css").is_file())
            self.assertTrue((app_out / "share/themes/DesktopTheme/gtk-4.0/gtk.css").is_file())
            self.assertTrue((app_out / "xdg/kdeglobals").is_file())
            if Path("/usr/share/Kvantum").is_dir():
                self.assertTrue((app_out / "share/themes/DesktopTheme/Kvantum/DesktopTheme.kvconfig").is_file())

    def test_carfile_unpremultiplies_ga8_grayscale_alpha(self):
        sys.path.insert(0, str(LOOKS_DIR.parent))
        import carfile
        img = carfile.to_picture(bytes([41, 41]), 1, 1, b" 8AG")
        self.assertEqual(img.getpixel((0, 0)), (255, 255, 255, 41))

    def test_cursor_asset_skips_32_byte_bitmap_header_without_breaking_kcgx(self):
        import struct
        from types import SimpleNamespace
        sys.path.insert(0, str(LOOKS_DIR.parent))
        import make_cursors

        class FakeBinary:
            def __init__(self, symbols, buf):
                self.path = Path("CursorAsset")
                self.symbols = symbols
                self._buf = buf

            def bytes_at(self, address, count):
                return bytes(self._buf[address:address + count])

        buf = bytearray(4096)

        # CursorAsset layout: _cursors -> (cid=1, entry_ptr) -> entry -> bmp_ptr -> 32-byte header + pixels
        cursors_addr = 64
        entry_ptr = 128
        bmp_ptr = 256
        struct.pack_into("<QQQQ", buf, cursors_addr, 1, entry_ptr, 0, 0)
        struct.pack_into("<4dQfIQ", buf, entry_ptr, 9.0, 18.0, 4.0, 9.0, 1, 0.0, 0, 1)
        struct.pack_into("<Q", buf, entry_ptr + 56, bmp_ptr)
        struct.pack_into("<QQdd", buf, bmp_ptr, 9, 18, 4.0, 9.0)
        pixels = bytearray(9 * 18 * 4)
        pixels[0:4] = bytes([10, 20, 30, 255])       # (0, 0) BGRA -> RGBA (30, 20, 10, 255)
        pixels[8 * 4:8 * 4 + 4] = bytes([40, 50, 60, 255])  # (8, 0) BGRA -> RGBA (60, 50, 40, 255)
        buf[bmp_ptr + 32:bmp_ptr + 32 + len(pixels)] = pixels

        ca_cursor = make_cursors.core_graphics_cursor(
            FakeBinary([SimpleNamespace(name="_cursors", address=cursors_addr)], buf),
            "IBeam",
        )
        ca_img = ca_cursor["bitmaps"][0][1][0]
        self.assertEqual(ca_img.size, (9, 18))
        self.assertEqual(ca_img.getpixel((0, 0)), (30, 20, 10, 255))
        self.assertEqual(ca_img.getpixel((8, 0)), (60, 50, 40, 255))

        # Sea Lion _kCGXIBeamCursor layout: 8-byte (<II) header + pixels
        cg_ptr = 1280
        cg_bmp_ptr = 1408
        struct.pack_into("<4d", buf, cg_ptr, 9.0, 18.0, 4.0, 9.0)
        struct.pack_into("<IfQ", buf, cg_ptr + 32, 1, 0.0, 1)
        struct.pack_into("<Q", buf, cg_ptr + 48, cg_bmp_ptr)
        struct.pack_into("<II", buf, cg_bmp_ptr, 9, 18)
        cg_pixels = bytearray(9 * 18 * 4)
        cg_pixels[0:4] = bytes([70, 80, 90, 255])
        buf[cg_bmp_ptr + 8:cg_bmp_ptr + 8 + len(cg_pixels)] = cg_pixels

        cg_cursor = make_cursors.core_graphics_cursor(
            FakeBinary([SimpleNamespace(name="_kCGXIBeamCursor", address=cg_ptr)], buf),
            "IBeam",
        )
        cg_img = cg_cursor["bitmaps"][0][1][0]
        self.assertEqual(cg_img.size, (9, 18))
        self.assertEqual(cg_img.getpixel((0, 0)), (90, 80, 70, 255))

    def test_backlight_and_media_keys_bind_to_shell_actions(self):
        sys.path.insert(0, str(SESSION_SOURCE_DIR))
        import make_wayfire_config
        plain = tomllib.loads((CONFIG_DIR / "plain.toml").read_text())
        for action, key in (
            ("brightness_up", "KEY_BRIGHTNESSUP"),
            ("brightness_down", "KEY_BRIGHTNESSDOWN"),
            ("media_play_pause", "KEY_PLAYPAUSE"),
            ("media_next", "KEY_NEXTSONG"),
            ("media_previous", "KEY_PREVIOUSSONG"),
        ):
            self.assertEqual(plain["shortcuts"][action], key)
        lines = make_wayfire_config.shortcut_section(plain, {})
        self.assertIn("repeatable_binding_brightness_up = KEY_BRIGHTNESSUP", lines)
        self.assertIn("repeatable_binding_brightness_down = KEY_BRIGHTNESSDOWN", lines)
        self.assertIn("binding_media_play_pause = KEY_PLAYPAUSE", lines)
        self.assertIn("binding_media_next = KEY_NEXTSONG", lines)
        self.assertIn("binding_media_previous = KEY_PREVIOUSSONG", lines)


class TestFeatureModularity(SessionTestCase):
    def test_all_features_valid_with_strings_and_no_shared_collision(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import features
            import user_choices
        finally:
            del sys.path[:2]
        plain = tomllib.loads((CONFIG_DIR / "plain.toml").read_text())
        strings = plain.get("strings", {})
        features_dir = SHELL_SOURCE_DIR / "features"
        shared_habit_features = {
            "app_grid_order", "dock_badges", "dock_click", "dock_hiding", "dock_magnification",
            "minimize_target", "overview_group_icons", "quit", "title_double_click", "window_drag_key",
        }
        for folder in sorted(features_dir.iterdir()):
            manifest_path = folder / "feature.toml"
            if not manifest_path.is_file():
                continue
            text = manifest_path.read_text()
            manifest = tomllib.loads(text)
            with self.subTest(feature=folder.name):
                self.assertEqual(features.problems_of(manifest, folder), [])
                for ref in re.findall(r"\{string:([a-z_]+)\}", text):
                    self.assertIn(ref, strings)
                for variant in manifest.get("variants", {}).values():
                    if folder.name in shared_habit_features:
                        self.assertEqual(sum(map(len, variant.get("set", {}).values())), 1)
                        continue
                    for table, keys in variant.get("set", {}).items():
                        for key in keys:
                            self.assertFalse(
                                user_choices.is_shared(table, key),
                                f"{folder.name} sets shared key {table}.{key}",
                            )

    def test_dashboard_feature_controls_vwidth(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import make_wayfire_config
        finally:
            del sys.path[:2]
        core_off, _, _ = make_wayfire_config.desktop_sections(
            {"desktops": {"count": 3}, "features": {"dashboard": "off"}}, {}, []
        )
        core_default, _, _ = make_wayfire_config.desktop_sections(
            {"desktops": {"count": 3}}, {}, []
        )
        core_on, _, _ = make_wayfire_config.desktop_sections(
            {"desktops": {"count": 3}, "features": {"dashboard": "on"}}, {}, []
        )
        self.assertIn("vwidth = 3", core_off)
        self.assertIn("vwidth = 3", core_default)
        self.assertIn("vwidth = 4", core_on)

    def test_computer_wide_settings_stay_shared(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import user_choices
        finally:
            del sys.path[:2]
        self.assertTrue(user_choices.is_shared("power", "background_pause"))
        self.assertTrue(user_choices.is_shared("lock", "fingerprint_unlock"))
        self.assertTrue(user_choices.is_shared("authentication", "fingerprint_unlock"))

    def test_background_pause_exemptions(self):
        import importlib.machinery
        import importlib.util
        from unittest import mock

        script = SESSION_SOURCE_DIR / "bin" / "mavernix-background-pause"
        loader = importlib.machinery.SourceFileLoader("mavernix_background_pause", str(script))
        spec = importlib.util.spec_from_loader(loader.name, loader)
        mod = importlib.util.module_from_spec(spec)
        loader.exec_module(mod)

        for app in ("mavernix-finder", "mavernix-terminal", "foot"):
            self.assertNotIn(app, mod.BUILTIN_EXEMPT)
        for app in ("mavernix-shell", "qs", "wayfire", "steam"):
            self.assertIn(app, mod.BUILTIN_EXEMPT)

        exempt_norms = {mod.norm(x) for x in mod.BUILTIN_EXEMPT}
        with (
            mock.patch.object(Path, "read_text", return_value="qs\n"),
            mock.patch("os.readlink", side_effect=OSError),
        ):
            self.assertTrue(mod.unit_has_matching_process({"12345"}, exempt_norms))

        # Truncated Linux comm falls back to exe basename.
        with (
            mock.patch.object(Path, "read_text", return_value="mavernix-termin\n"),
            mock.patch("os.readlink", return_value="/usr/bin/mavernix-terminal"),
        ):
            self.assertTrue(
                mod.unit_has_matching_process({"12345"}, {mod.norm("mavernix-terminal")}, substring=True)
            )
            self.assertFalse(mod.unit_has_matching_process({"12345"}, exempt_norms))

        with (
            mock.patch.object(Path, "read_text", return_value="mavernix-finder\n"),
            mock.patch("os.readlink", return_value="/usr/bin/mavernix-finder"),
        ):
            self.assertTrue(
                mod.unit_has_matching_process({"12345"}, {mod.norm("mavernix-finder")}, substring=True)
            )
            self.assertFalse(mod.unit_has_matching_process({"12345"}, exempt_norms))

        bg_qml = (SHELL_SOURCE_DIR / "BackgroundPause.qml").read_text()
        self.assertIn('"--wake"', bg_qml)
        self.assertIn("controller.wakeActive(ids)", bg_qml)

    def test_restart_shell_isolates_processes(self):
        restart_script = (SESSION_SOURCE_DIR / "bin" / "mavernix-restart-shell").read_text()
        self.assertIn("systemd-run", restart_script)
        self.assertIn("--slice=session.slice", restart_script)
        self.assertIn("start_detached mavernix-finder --dbus", restart_script)
        self.assertIn('start_detached qs -p "$SHELL_DIR"', restart_script)

    def test_dock_mask_and_hover_fallback(self):
        dock_qml = (SHELL_SOURCE_DIR / "Dock.qml").read_text()
        self.assertNotIn("item: pointerArea", dock_qml)
        self.assertIn("y: Math.floor(dock.height - pointerArea.height)", dock_qml)
        self.assertIn("id: pointerFallback", dock_qml)
        self.assertIn("pointer.hovered || pointerFallback.containsMouse", dock_qml)
        self.assertIn("pointerInside || menuHoldsPointer", dock_qml)
        self.assertIn("trackedPointerX", dock_qml)
        self.assertNotIn("pointerArea.x + pointerFallback.mouseX", dock_qml)

    def test_dock_coalesces_desktop_entry_rescans(self):
        dock_qml = (SHELL_SOURCE_DIR / "Dock.qml").read_text()
        self.assertIn("property var installedApplications: []", dock_qml)
        self.assertIn("function refreshInstalledApplications()", dock_qml)
        self.assertIn("Qt.callLater(dock.refreshInstalledApplications)", dock_qml)
        self.assertNotIn("const installed = DesktopEntries.applications.values", dock_qml)

    def test_mirror_music_app_art_to_itunes(self):
        import tempfile

        backend_dir = str(Path(__file__).resolve().parent.parent / "src" / "apps" / "theme-installer" / "backend")
        sys.path.insert(0, backend_dir)
        try:
            import make_app_assets
        finally:
            sys.path.pop(0)

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            music_dir = root / "images" / "apps" / "music"
            music_dir.mkdir(parents=True)
            (music_dir / "moj-play.png").write_bytes(b"1x")
            (music_dir / "moj-play@2x.png").write_bytes(b"2x")
            app_assets = root / "app-assets"
            make_app_assets._mirror_generated_app_art(root / "images", app_assets)
            self.assertEqual((app_assets / "itunes" / "moj-play@2x.png").read_bytes(), b"2x")
            self.assertEqual((app_assets / "itunes" / "moj-play.png").read_bytes(), b"2x")

    def test_window_overview_strip_shrinking_and_close_button(self):
        qml = (SHELL_SOURCE_DIR / "WindowOverview.qml").read_text()
        self.assertIn("readonly property real stripPictureGap:", qml)
        self.assertIn("readonly property real stripScale:", qml)
        self.assertIn("readonly property real scaleDown: overview.stripScale", qml)
        self.assertIn("overview.stripScale * startScale", qml)
        self.assertIn("margin: desktopItem.closeSize / 2 + 4", qml)
        self.assertIn("closeCircle.hovered || closeArea.containsMouse", qml)
        self.assertIn("property bool removingDesktop: false", qml)

    def test_font_rendering_presets_and_env_lines(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import font_rendering
        finally:
            del sys.path[:2]

        self.assertEqual(font_rendering.MODES, ("stock", "clearstem", "oled", "accurate", "hidpi"))
        self.assertEqual(font_rendering.normalize_mode("unknown"), "stock")
        stock = font_rendering.preset_env("stock")
        self.assertEqual(set(stock.keys()), set(font_rendering.ENV_NAMES))
        self.assertTrue(all(v == "" for v in stock.values()))

        clearstem = font_rendering.preset_env("clearstem", "/run/test/fonts.conf")
        self.assertEqual(clearstem["FONTCONFIG_FILE"], "/run/test/fonts.conf")
        self.assertEqual(clearstem["CLEARSTEM_MODE"], "linear:1.8,0.25")
        self.assertEqual(clearstem["CLEARSTEM_CAIRO_GAMMA"], "linear:1.8,0.25")
        self.assertEqual(clearstem["CLEARSTEM_GTK_GAMMA"], "linear:1.8,0.25")
        self.assertEqual(clearstem["CLEARSTEM_DARKEN"], "1.0")
        self.assertEqual(clearstem["QML_DISABLE_DISTANCEFIELD"], "1")
        self.assertEqual(clearstem["QT_SCALE_FACTOR_ROUNDING_POLICY"], "PassThrough")
        self.assertIn("truetype:no-stem-darkening=0", clearstem["FREETYPE_PROPERTIES"])

        oled = font_rendering.preset_env("oled")
        self.assertEqual(oled["CLEARSTEM_MODE"], "oled")
        self.assertEqual(oled["CLEARSTEM_CAIRO_GAMMA"], "perceptual:1.45,0.90")

        accurate = font_rendering.preset_env("accurate")
        self.assertEqual(accurate["CLEARSTEM_MODE"], "accurate")
        self.assertEqual(accurate["CLEARSTEM_DARKEN"], "0")
        self.assertEqual(accurate["CLEARSTEM_CAIRO_GAMMA"], "linear:srgb,0.0")
        self.assertIn("truetype:no-stem-darkening=1", accurate["FREETYPE_PROPERTIES"])

        hidpi = font_rendering.preset_env("hidpi")
        self.assertEqual(hidpi["CLEARSTEM_MODE"], "perceptual:1.35,0.92")
        self.assertEqual(hidpi["CLEARSTEM_DARKEN"], "0.6")
        self.assertIn("500,250,1000,175", hidpi["FREETYPE_PROPERTIES"])

        lines = font_rendering.environment_lines("stock", before={"DESKTOP_BEFORE_FONTCONFIG_FILE": "/custom.conf"})
        self.assertIn("export FONTCONFIG_FILE=/custom.conf", lines)
        self.assertIn("unset CLEARSTEM_MODE", lines)

    def test_make_app_theme_font_rendering(self):
        self.environment["MAVERNIX_CLEARSTEM_AVAILABLE"] = "1"
        output_on = self.home / "app-theme-on"
        self.run_script("make_app_theme.py", THEMES_DIR / "plain", output_on,
                        "--font-rendering", "clearstem", "--base-fontconfig", "/tmp/base.conf")
        fc_rule = output_on / "xdg" / "fontconfig" / "conf.d" / "60-mavernix-font-rendering.conf"
        fc_wrap = output_on / "xdg" / "fontconfig" / "fonts.conf"
        self.assertTrue(fc_rule.is_file())
        self.assertIn("<const>hintnone</const>", fc_rule.read_text())
        self.assertIn("<const>none</const>", fc_rule.read_text())
        self.assertTrue(fc_wrap.is_file())
        self.assertIn("/tmp/base.conf", fc_wrap.read_text())
        self.assertIn(str(fc_rule.parent), fc_wrap.read_text())

        gtk3 = (output_on / "xdg" / "gtk-3.0" / "settings.ini").read_text().splitlines()
        gtk4 = (output_on / "xdg" / "gtk-4.0" / "settings.ini").read_text().splitlines()
        for key in ("gtk-xft-antialias=1", "gtk-xft-hinting=0", "gtk-xft-hintstyle=hintnone", "gtk-xft-rgba=none"):
            self.assertIn(key, gtk3)
            self.assertIn(key, gtk4)
        self.assertNotIn("gtk-hint-font-metrics=0", gtk3)
        self.assertNotIn("gtk-font-rendering=manual", gtk3)
        self.assertIn("gtk-hint-font-metrics=0", gtk4)
        self.assertIn("gtk-font-rendering=manual", gtk4)

        output_off = self.home / "app-theme-off"
        self.run_script("make_app_theme.py", THEMES_DIR / "plain", output_off, "--font-rendering", "stock")
        self.assertFalse((output_off / "xdg" / "fontconfig" / "conf.d" / "60-mavernix-font-rendering.conf").exists())
        self.assertFalse((output_off / "xdg" / "fontconfig" / "fonts.conf").exists())
        self.assertNotIn("gtk-xft-hintstyle=hintnone",
                         (output_off / "xdg" / "gtk-4.0" / "settings.ini").read_text())

    def test_interface_settings_font_rendering(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import write_interface_settings
        finally:
            del sys.path[:2]
        theme = {"controls": {}}
        self.assertNotIn("font-hinting", write_interface_settings.wanted_interface_values(theme))
        self.assertNotIn("font-hinting",
                         write_interface_settings.wanted_interface_values(theme, {"fonts": {"rendering": "stock"}}))
        wanted = write_interface_settings.wanted_interface_values(theme, {"fonts": {"rendering": "clearstem"}})
        self.assertEqual(wanted["font-antialiasing"], "grayscale")
        self.assertEqual(wanted["font-hinting"], "none")
        self.assertEqual(wanted["font-rendering"], "manual")

    def test_setups_pick_font_rendering_requests_restart(self):
        self.environment["XDG_CONFIG_HOME"] = str(self.home / "config")
        self.environment["MAVERNIX_CLEARSTEM_AVAILABLE"] = "1"
        result = self.run_script("setups.py", "pick", "plain", "font_rendering", "clearstem")
        answer = json.loads(result)
        self.assertTrue(answer["restart"])
        self.assertNotIn("problem", answer)
        chosen = json.loads((self.home / "config" / "mavernix" / "plain.json").read_text())
        self.assertEqual(chosen["fonts"]["rendering"], "clearstem")

    def test_clearstem_missing_reports_and_blocks(self):
        sys.path[:0] = [self.folder.name, str(SESSION_SOURCE_DIR)]
        try:
            import font_rendering
        finally:
            del sys.path[:2]

        with tempfile.TemporaryDirectory() as tmp:
            with_marker = Path(tmp) / "libwith.so"
            without_marker = Path(tmp) / "libwithout.so"
            empty_file = Path(tmp) / "empty.so"
            with_marker.write_bytes(b"\x7fELF\x00CLEARSTEM_DARKEN\x00")
            without_marker.write_bytes(b"\x7fELF\x00STOCK\x00")
            empty_file.write_bytes(b"")
            self.assertTrue(font_rendering._binary_contains(with_marker, b"CLEARSTEM_DARKEN"))
            self.assertFalse(font_rendering._binary_contains(without_marker, b"CLEARSTEM_DARKEN"))
            self.assertFalse(font_rendering._binary_contains(empty_file, b"CLEARSTEM_DARKEN"))

        self.environment["XDG_CONFIG_HOME"] = str(self.home / "config")
        self.environment["MAVERNIX_CLEARSTEM_AVAILABLE"] = "0"

        listed = json.loads(self.run_script("setups.py", "list"))
        plain_setup = next(s for s in listed["setups"] if s["name"] == "plain")
        self.assertEqual(
            plain_setup["clearstem_missing"],
            ["freetype2-clearstem", "cairo-clearstem", "gtk4-clearstem"],
        )
        fr = next(f for f in plain_setup["features"] if f["name"] == "font_rendering")
        stock_variant = next(v for v in fr["variants"] if v["name"] == "stock")
        clearstem_variant = next(v for v in fr["variants"] if v["name"] == "clearstem")
        self.assertEqual(stock_variant["blocked"], "")
        self.assertIn("freetype2-clearstem", clearstem_variant["blocked"])
        self.assertIn("cairo-clearstem", clearstem_variant["blocked"])
        self.assertIn("gtk4-clearstem", clearstem_variant["blocked"])

        picked = json.loads(self.run_script("setups.py", "pick", "plain", "font_rendering", "clearstem"))
        self.assertIn("problem", picked)
        self.assertIn("freetype2-clearstem", picked["problem"])
        self.assertFalse((self.home / "config" / "mavernix" / "plain.json").exists())

        output_fallback = self.home / "app-theme-fallback"
        theme_res = self.run_script("make_app_theme.py", THEMES_DIR / "plain", output_fallback,
                                    "--font-rendering", "clearstem", may_fail=True)
        self.assertEqual(theme_res.returncode, 0)
        self.assertIn("Clearstem", theme_res.stderr)
        self.assertFalse((output_fallback / "xdg" / "fontconfig" / "conf.d" / "60-mavernix-font-rendering.conf").exists())

        env_res = self.run_script("font_rendering.py", "clearstem", may_fail=True)
        self.assertEqual(env_res.returncode, 0)
        self.assertIn("Clearstem", env_res.stderr)
        self.assertIn("unset CLEARSTEM_MODE", env_res.stdout)

    def test_native_text_rendering_enabled_with_disable_distancefield(self):
        plugin_cpp = (SHELL_SOURCE_DIR / "native" / "plugin.cpp").read_text()
        self.assertIn('qEnvironmentVariableIntValue("QML_DISABLE_DISTANCEFIELD")', plugin_cpp)
        self.assertIn("QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering)", plugin_cpp)

    def test_menu_and_panel_text_snap_to_device_pixels(self):
        menu_overlay = (SHELL_SOURCE_DIR / "MenuOverlay.qml").read_text()
        menu_box = (SHELL_SOURCE_DIR / "MenuBox.qml").read_text()
        panel_title = (SHELL_SOURCE_DIR / "PanelTitle.qml").read_text()
        self.assertIn("overlay.devicePixelRatio", menu_overlay)
        self.assertIn("function snap(value)", menu_overlay)
        self.assertIn("dpr: overlay.dpr", menu_overlay)
        self.assertIn("function snap(value)", menu_box)
        self.assertIn("y: menu.snap(menu.looks.text_baseline_row - baselineOffset)", menu_box)
        self.assertIn("y: menu.snap(menu.looks.padding + menu.topStrip)", menu_box)
        self.assertIn("item.dpr = Qt.binding(() => menu.dpr)", menu_box)
        self.assertIn("panel?.devicePixelRatio", panel_title)
        self.assertIn("y: title.snap((parent.height - height) / 2)", panel_title)

    def test_window_overview_fast_flick_preserves_windows(self):
        qml = (SHELL_SOURCE_DIR / "WindowOverview.qml").read_text()
        self.assertIn("if (commit && !open) {\n            open = true\n        }\n        scrubbing = false", qml)
        self.assertIn("if (!showing && !pendingScrub && !pendingScrubEnded) {\n            allWindows = []", qml)
        self.assertIn("if (overview.pendingScrub || overview.pendingScrubEnded)", qml)
        self.assertIn("if (commit && !overview.open && overview.allWindows.length === 0)", qml)


if __name__ == "__main__":
    unittest.main()
