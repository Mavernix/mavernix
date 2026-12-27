# Contributing

Thanks for wanting to help! :) Bug reports, themes, docs fixes and code are all welcome, and plenty of it needs no C++ at all.

## What Mavernix is

A Linux desktop that can look and behave like the classic Mac OS X versions, or like a mix of them that never existed. It ships no Apple files: the looks are made on your computer, from an installer you own.

It is built so that you can swap the pieces:

- **Themes** say how it looks: colours, sizes, pictures, animations.
- **Features** say what it can do. Each comes in variants you can pick or turn off, like the Notification Center: off, a list, or with a Today view.
- **Setups** say what belongs together: a theme plus a choice of features.
- **The user** has the last word and can change any of it.

## Where things are

| Folder | What's in it | Language |
|---|---|---|
| `src/shell/` | menu bar, Dock, notifications, search and so on | QML |
| `src/shell/features/` | the features, a folder for each | TOML, QML |
| `src/compositor/` | window frames, snapping, gestures (Wayfire plugins) | C++ |
| `src/apps/` | Settings, Setups, App Store, Theme Installer | C++, QML, Python |
| `src/session/` | what runs at login and turns configs into settings | Python, shell |
| `data/` | themes and setups | TOML |
| `docs/`, `tests/`, `dev/`, `packaging/` | what they say | |

More in [how the desktop is put together](docs/architecture.md), [features and setups](docs/features.md) and [themes](docs/themes/README.md).

## The rules

### 1. Talk first, for anything bigger

If it's more than a small fix, open an issue or ask on Discord before you write it. That saves work on both sides.

### 2. Keep pull requests small

One pull request does one thing. If yours does more, split it into chunks that each work on their own.

| Lines changed | What happens |
|---|---|
| up to 500 | just right |
| 500 to 700 | still fine |
| more than 700 | it will take a while to be reviewed and merged |
| ridiculously big | it will probably be ignored until you split it |

Added and removed lines both count. Generated files and files that were only moved don't. Have a big change that really can't be split? Ask before you start.

### 3. No Apple files

Never commit an installer or anything taken from one: pictures, icons, sounds, fonts, wallpapers, themes made from them, or screenshots that show them. Numbers and facts about a file format are fine. Things in the desktop get neutral names; people can change the words themselves in Setups.

### 4. Never ask which theme is running

No `if (isSomeTheme)` in the code. A different look is a value in the theme. A different behaviour is a variant of a feature. A test checks this.

### 5. It has to work everywhere

Every feature works with the `plain` theme too, and turned off it is really gone: no icon, no key, nothing loaded.

### 6. Credit people

If you bring over somebody else's code, say so in the file and make them the author or co-author of the commit. Check that its licence allows it.

### 7. Understand what you send

AI tools are okay. But you should have read, run and understood the code, and be able to answer questions about it.

## Try it and check it

```sh
dev/run-in-container        # the desktop in a window, nothing installed (needs Podman and vncviewer)
dev/run-in-container shell  # after a change in src/shell/: takes a few seconds
dev/run-in-container stop   # after any other change: stop, then start again
```

`MAVERNIX_THEMES=1` in front lends it the themes you imported. The logs are in `dev/out/build.log` and `dev/out/state/`.

Before you open a pull request:

```sh
meson setup build && meson compile -C build && meson test -C build
ruff check .
clang-format --dry-run --Werror $(git ls-files '*.cpp' '*.hpp')
```

CI runs the same. Changed how something looks? Add a screenshot to the pull request, without Apple's artwork in it (the `plain` theme is good for that). Changed a theme? `mavernix-check-theme FOLDER` checks it.

## Code style

- Readable beats clever. Names say what things are, with units where it isn't obvious (`duration_ms`).
- Start each file with a short comment saying what it's for. Comment the why, not the what.
- Match the style of the file you're in. No dead code.
- Error messages say what went wrong and what to check.
- Test the logic that can break quietly: parsers, geometry, rules. Not pixels.

## Commits

One change per commit. Start with `feat:`, `fix:`, `docs:` or `chore:`, for example `fix: the dock keeps its size after a theme switch`.

## Reporting bugs

Use the bug report form on GitHub. It asks for your distribution, your Wayfire and Quickshell versions, and the end of `session.log` and `login.log` in `$XDG_RUNTIME_DIR/mavernix/` (for the Theme Installer: `~/.cache/mavernix/theme-installer.log`).

Found a security problem? Please report it privately, as [SECURITY.md](SECURITY.md) explains.

## Licence

By contributing, you agree that your work is published under the GNU General Public License, version 3 or later.
