# Publishing an app in the App Store

The App Store (`mavernix-app-store`) offers apps made for Mavernix. It finds them on GitHub: every repository of the Mavernix organisation with the topic `mavernix-app` is an app. What the store shows and installs comes from the repository's latest release. So publishing an app, or an update to it, is making a release. [Bandstand](https://github.com/Mavernix/bandstand) is a working example.

## What a release needs

Three kinds of files, attached to the release:

| File | What it is |
|---|---|
| `mavernix-app.toml` | the listing: what the store shows (below) |
| the files the listing names | its icon and screenshots |
| `NAME-x86_64.tar.gz` | the bundle: everything the app needs to run, in one folder called `NAME/`, where NAME is the repository's name |

The release's tag is the version (`v1.2.0` shows as 1.2.0). Its notes are shown under "What's New", and can use Markdown.

## The listing

```toml
title = "Bandstand"
summary = "A music player for YouTube Music"   # one line, under the name
category = "Music"                             # optional
developer = "Mavernix"                         # optional; the organisation if left out
license = "GPL-3.0-or-later"                   # optional
description = """
Optional. A few paragraphs for the app's page, in Markdown.
"""

# Files attached to the release.
icon = "bandstand.svg"                         # optional; SVG or PNG, square
screenshots = ["screenshot.png"]               # optional

# Inside the bundle.
command = "bin/bandstand"                      # the program to start
desktop_entry = "share/applications/bandstand.desktop"
```

An app made for one look can say which theme it needs, and the store leaves it out of its pages while that theme isn't installed:

```toml
requires_theme = "sea-lion"                    # optional; a theme's name, or a list of names (any one will do)
```

An app can also name its icon in the icon theme, the way its desktop entry does. The store and the installed app then show the theme's icon of that name where the theme has one, and the listing's `icon` where it doesn't:

```toml
icon_name = "bandstand"                        # optional; letters, digits, ., - and _
```

A theme imported from an installer can carry Apple's icons under such names (`make_icons.py`), so an app that stands in for a Mac program gets the real one there and its own elsewhere.

Where there is neither, the store tries more names in the icon theme, in order, before it shows the plain program. Give the kind of program, so the system's icon for it stands in:

```toml
fallback_icon_names = ["multimedia-player", "audio-x-generic"]   # optional
```

Mavernix brings Adwaita and its legacy colour icons, so a name from those is always found: `accessories-text-editor`, `utilities-terminal`, `utilities-system-monitor`, `preferences-desktop-font`, `x-office-calendar`, `applications-multimedia`, `applications-graphics` and the like. Put the names of richer themes (Breeze, Papirus) before them.

A theme counts as installed when `~/.local/share/mavernix/themes/NAME/theme.toml` (what the Theme Installer writes) or a `mavernix/themes/NAME/theme.toml` in `XDG_DATA_DIRS` (a theme that comes with the desktop) exists. An app that is already installed stays in the store, so it can be opened and removed, even if its theme is taken away. Asking the store to install an app that needs a theme you don't have says which one. The names are the theme folders: `sea-lion`, `sea-lion-dark`, `mojave`, `mojave-dark`.

## The bundle

The store unpacks the bundle into `~/.local/share/mavernix/apps/NAME/bundle/`. It copies the desktop entry to `~/.local/share/applications/`, pointing its `Exec` at `command` and its `Icon` at the listing's icon. With an `icon_name`, the entry's `Icon` is that name instead, and the listing's icon (an SVG, or a square PNG) goes into `~/.local/share/icons/hicolor/` under it, the theme every icon theme falls back to; removing the app takes it away again. A listing without an icon, or whose icon the release lacks, shows the icon theme's plain program in the store, and the entry keeps its own `Icon`. That puts the app in the app grid. Name the entry after the app's window: the dock recognises windows by it (`QGuiApplication::setDesktopFileName` in a Qt app).

To have the title bar run on into your toolbar, as the store's does, add `X-Mavernix-JoinedToolBar=true` to the desktop entry. Your toolbar then has to carry on the title bar's look itself.

A bundle has to run wherever it lands, so:

- **The program finds its files next to itself**, not at a fixed path: QML, helpers and the like relative to where the program is (`QCoreApplication::applicationDirPath()`).
- **It brings what Mavernix doesn't.** Mavernix already needs Qt 6 (Quick, Multimedia, SVG, Wayland) and Python 3, so those are there. Anything else goes into the bundle. Python packages go in as pure-Python wheels, so they work with any Python 3.
- **It's built on the oldest system Mavernix supports**, Fedora 44 today. A program built against an older glibc and Qt also runs on newer ones (Fedora 45, Arch); the other way round it doesn't.

Bandstand's `packaging/make-bundle` does all of this in a Fedora 44 container, and its `.github/workflows/release.yml` runs it and makes the release when a version tag is pushed.

## What the store checks

- The bundle's checksum. GitHub gives one for every file attached to a release, and the store won't install a bundle that doesn't match it.
- That the bundle is one folder named after the app, with nothing in it that would land outside that folder, no device files, and no set-user-ID programs.
- That `command` and `desktop_entry` are paths inside the bundle, and are there.

A repository whose release lacks something is left out of the store, and the reason is written to the store's log, `~/.cache/mavernix/app-store.log`.

## Many apps in one repository

A family of apps can live in one repository instead of one each. The store reads the organisation's `apps_repository` under `[app_store]` (`mavernix-apps`) the way it reads the extensions repository: one release, with a list. The apps show and install like any other; there's no topic to set. Its latest release holds:

| File | What it is |
|---|---|
| `apps.toml` | the list: a table for each app |
| the files it names | the icons and screenshots |
| `NAME-x86_64.tar.gz` | each app's bundle, as one folder called `NAME/`, built as above |

An entry is the listing above, as a table named after the app, plus a `version` (the store offers an update when it changes):

```toml
[textedit]
title = "TextEdit"
summary = "Write and edit text, rich text and documents."
version = "0.1.0"
icon = "textedit.svg"
command = "bin/mavernix-textedit"
desktop_entry = "share/applications/mavernix-textedit.desktop"
# optional: description, category, developer, license, screenshots, as above
```

The release's tag and notes are shared by all its apps, so the repository publishes one release for all of them. An app's `NAME` and `version` may hold only letters, digits, `.`, `-` and `_` (and the name no `.` first); the store leaves out an entry that doesn't, or whose bundle the release lacks, and writes the reason to its log. If two things share a name, the store keeps an app of its own repository first, then one of this repository, then an extension. If the repository can't be read, the store says so and still shows the rest. Leave `apps_repository` empty to turn it off.

## Extensions

The store also offers extensions (see [extensions.md](extensions.md)). They come from one repository of the organisation, `extensions_repository` under `[app_store]` (`mavernix-extensions`), and not one repository each. Its latest release holds:

| File | What it is |
|---|---|
| `extensions.toml` | the list: a table for each extension |
| the files it names | the icons, and screenshots if any |
| `NAME.tar.gz` | the extension's folder, as one folder called `NAME/` that holds its `extension.toml` |

```toml
[airpods]
title = "AirPods"
summary = "The charge of your AirPods, in the panel."   # one line, under the name
version = "0.1.1"                                       # the store offers an update when it changes
icon = "airpods.svg"                                    # optional, as for an app
# optional: description, category, developer, license, screenshots, as for an app
```

The store unpacks `NAME/` into `~/.config/mavernix/extensions/`, where the desktop looks for the user's own, and checks the download's checksum like an app's. It leaves a file `.app-store.json` in the folder; a folder without it is the user's, and the store neither replaces nor removes it. Once it's in place, the store runs `mavernix-extensions-changed`, which has the running desktop look for its extensions again: a new extension is switched on at once, an update stays on or off as it was, and a removed one stops. The store's pages show extensions apart from the apps, under a heading of their own. The mavernix-extensions repository makes these files with `packaging/make-release`.

Two things to know about an installed extension:

- **It runs inside the desktop**, not as a program of its own, with the rights of the desktop. The checksum only shows the download is the file the release holds. Install extensions from sources you trust.
- **It takes the place of a packaged extension of the same name** in `/usr/share/mavernix/extensions/`, as any extension in the user's folder does (see [extensions.md](extensions.md)). Removing it brings the packaged one back.

An extension's `NAME` and `version` may hold only letters, digits, `.`, `-` and `_`, and must not start with a dot; the store leaves out an entry that doesn't. If the extensions can't be read (the release has no `extensions.toml`, say), the store says so and still shows the apps.

## Trying a release before it's public

`MAVERNIX_APP_STORE_API` points the store at another copy of GitHub's API. It's what `tests/test_app_store.py` does: a small local web server answers like GitHub would.

```sh
MAVERNIX_APP_STORE_API=http://127.0.0.1:8000/api mavernix-app-store
```

The server needs `api/orgs/Mavernix/repos` (a list of repositories with their `topics`) and `api/repos/Mavernix/NAME/releases/latest` (a release whose `assets` have a `name`, `size`, `browser_download_url` and `digest`), as GitHub's API returns them.
