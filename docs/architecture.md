# How Mavernix works, and how to add to it

Mavernix is a desktop made of a few parts:

- [Wayfire](https://github.com/WayfireWM/wayfire) manages the windows. We add plugins to it.
- [Quickshell](https://quickshell.org) runs our shell: the menu bar, the Dock, the app grid, notifications.
- Python scripts start it all and turn config files into settings.
- Qt draws our own programs, such as System Preferences and Setups.

## The idea

Four things are kept apart:

| | Says | Is |
|---|---|---|
| **Theme** | how it looks | `theme.toml` and pictures |
| **Feature** | what it can do | a folder with a `feature.toml` |
| **Setup** | what belongs together | a config file: a theme and a choice of features |
| **User** | what they changed | `~/.config/mavernix/NAME.json` |

Each one can change what the ones before it say, so the user always wins.

**The code never asks which theme is running.** A new look is a value in the theme. A new behaviour is a feature. A test checks this.

## Folders

```
src/
  shell/              menu bar, Dock, app grid, search, lock screen    QML
    shell.qml           puts all parts together; start reading here
    features/           one folder for each feature                    TOML, QML
    status/             the small icons in the menu bar                QML
    native/             what QML can't do by itself                    C++
  compositor/         Wayfire plugins, one folder each                 C++
  session/            login, configs, features, setups                 Python, shell
    make_wayfire_config.py   writes the settings for Wayfire
    make_shell_config.py     writes the settings for the shell
    features.py              reads the features
    setups.py                makes, changes and lists setups
    user_choices.py          adds what the user changed
  apps/
    settings/           System Preferences                             C++
    setups/             the Setups window                              C++, QML
    app-store/          the App Store                                  C++, QML, Python
    theme-installer/    makes themes from an Apple installer           C++, QML, Python
      backend/looks/      one folder for each look it can make
data/
  config/             setups that come with Mavernix                   TOML
    plain.toml          the default settings, with comments
  themes/plain/       the only theme in the repository
docs/  tests/  dev/  packaging/
```

## What happens at login

```
start-desktop            picks the setup
  └ configure-desktop    joins theme, setup and the user's changes, and writes:
      ├ session.ini        for Wayfire
      ├ shell.json         for the shell and our programs
      └ looks for GTK and Qt programs
  └ Wayfire              starts, loads our plugins, starts the shell
      └ shell.qml        reads shell.json and shows the desktop
```

The files are written to `$XDG_RUNTIME_DIR/mavernix/`. The logs `login.log` and `session.log` are there too.

- **The user changes something:** it is saved in `~/.config/mavernix/NAME.json`. The shell watches that file, so most changes show at once.
- **The user switches the setup:** `mavernix-switch NAME` writes the files again and restarts the shell. Windows stay open.
- **The shell needs something from Wayfire,** such as a picture of a window: it asks over Wayfire's socket.

## I want to add…

| | Where | You write |
|---|---|---|
| [a switch for a setting that exists](#a-switch) | `src/shell/features/NAME/` | TOML |
| [another version of a feature](#another-version-of-a-feature) | the feature's folder | TOML, QML |
| [a new part of the desktop](#a-new-part-of-the-desktop) | `src/shell/features/NAME/` and `shell.qml` | TOML, QML |
| [something windows do](#something-windows-do) | `src/compositor/NAME/` | C++, Python, TOML |
| [a theme](#a-theme) | a theme folder and a config | TOML, pictures |
| [a setup](#a-setup) | `data/config/NAME.toml` | TOML |
| [a theme made from an Apple installer](looks.md) | `looks/NAME/` | TOML, Python |
| [an icon in the menu bar](panel-items.md) | `src/shell/status/` | QML, or only TOML |
| [something only some people want](extensions.md) | an extension, outside this repository | QML |

First ask: would somebody want it in one desktop and not in another? Then it is a feature. If it is simply better for everyone, just build it in.

### A switch

For a setting that is already in `plain.toml`. One file, no code. This is `src/shell/features/dock_magnification/feature.toml`:

```toml
api = 1
title = "Magnification"
summary = "Icons grow under the pointer."
area = "Dock"                  # the heading in the Setups window
since = "10.0"                 # the Mac OS X version it is from

[variants.off]
title = "Off"
set = { dock = { magnification = false } }

[variants.on]
title = "On"
set = { dock = { magnification = true } }
```

That's all. Setups shows it, saves it for each setup, and can restore it.

### Another version of a feature

The versions of a feature are its *variants*. To add one:

1. Put your QML file in the feature's folder.
2. Add it to the `feature.toml`:

   ```toml
   [variants.compact]
   title = "Compact"
   file = "Compact.qml"
   ```

3. Give it the same properties and functions as the other variants. Copy one of them to start.

You can try this without changing Mavernix: [a variant of one's own](features.md#a-variant-of-ones-own).

### A new part of the desktop

1. Make `src/shell/features/NAME/` with a `feature.toml` and your QML file. Give it an `off` variant, and say which one is the `default`:

   ```toml
   default = "simple"

   [variants.off]
   title = "Off"
   off = true

   [variants.simple]
   title = "On"
   file = "Simple.qml"
   ```

2. Give it a place in `src/shell/shell.qml`. `given` is what your QML file gets:

   ```qml
   FeatureSlot {
       id: myFeature
       feature: "NAME"
       features: features
       given: ({ settings: shell.settings, choices: userChoices })
   }
   ```

3. Does it need a key or a gesture? Add an action to `run()` in `shell.qml`, and name it under `[brings]` in the `feature.toml`. Then it goes away when the feature is off.

Without step 2 nothing loads your file. A test tells you if you forget it.

### Something windows do

This takes the most steps, because Wayfire plugins are C++. A small one to copy is `shake-to-find`:

1. **The plugin:** `src/compositor/NAME/`, with its options in `metadata/NAME.xml`. Add the folder to `src/compositor/meson.build`.
2. **The setting:** add it to `data/config/plain.toml`, with a comment, and to [configuration.md](configuration.md).
3. **The link between them:** in `src/session/make_wayfire_config.py`, load the plugin if the setting is on. See `shake_to_find_plugins()` and where it is called.
4. **The switch:** a `feature.toml`, as [above](#a-switch).

### A theme

Start from a theme that exists and change only what you want. No build is needed:

1. Write `~/.local/share/mavernix/themes/my-theme/theme.toml`:

   ```toml
   based_on = "plain"

   [theme]
   name = "My Theme"
   format = 0

   [panel]
   background = { gradient = ["#c04040", "#902020"] }
   ```

2. Write `~/.local/share/mavernix/config/my-theme.toml`, so that it can be picked:

   ```toml
   based_on = "plain"
   theme = "my-theme"

   [setup]
   title = "My Theme"
   description = "Red on top."
   ```

3. Check it with `mavernix-check-theme ~/.local/share/mavernix/themes/my-theme`, which finds misspelt keys.
4. Use it with `mavernix-switch my-theme`, or pick it in Setups.

All keys are in [the theme format](themes/README.md). Is a key missing that you need? Add it to the code with a plain fallback, and to those documents.

### A setup

A setup says only what is different from the one it is based on:

```toml
based_on = "sea-lion"

[setup]
title = "Sea Lion Remix"
description = "The look of 10.9 with the Today view of 10.10."

[features]
notification_center = "today"

[dock]
magnification = true
```

In `data/config/` it comes with Mavernix. In `~/.local/share/mavernix/config/` it is only yours. You don't have to write one by hand: Setups makes, exports and imports them.

## Rules

- It works with the `plain` theme.
- Off means gone: no icon, no key, nothing loaded.
- No Apple files in the repository.
- New behaviour comes with a test. Most are in `tests/test_session_config.py`.

More in [CONTRIBUTING.md](../CONTRIBUTING.md) and [features and setups](features.md).

## Try it

```sh
dev/run-in-container        # builds it and opens the desktop in a window
dev/run-in-container shell  # after a change in src/shell/: takes seconds
dev/run-in-container stop
```

Something doesn't show up? Look in `dev/out/state/login.log` first. It names features and files with mistakes.

## Where it ends up

| Installed | What |
|---|---|
| `PREFIX/share/mavernix/` | the shell, configs, themes |
| `PREFIX/lib/mavernix/session/` | the scripts |
| `PREFIX/lib/mavernix/wayfire/` | the Wayfire plugins |
| `PREFIX/lib/mavernix/bin/` | our programs |
| `PREFIX/lib/mavernix/qml/` | the shell's C++ part |

| The user's | What |
|---|---|
| `~/.config/mavernix/desktop` | which setup starts |
| `~/.config/mavernix/NAME.json` | what they changed in setup NAME |
| `~/.config/mavernix/features/` | their own variants and switches |
| `~/.config/mavernix/extensions/` | their extensions |
| `~/.local/share/mavernix/config/` | their setups, and those of imported themes |
| `~/.local/share/mavernix/themes/` | imported themes and their own |
| `~/.local/share/mavernix/apps/` | programs from the App Store |
