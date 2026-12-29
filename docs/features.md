# Features and setups

- **Themes** say how it looks.
- **Features** say what it can do.
- **Setups** say what belongs together.
- **The user** has the last word.

A value is looked up in that order: the feature's default, the theme and its
desktop config, the setup, and then what the user picked.

The window for all of this is **Setups** (`mavernix-setups`, also in
Settings › General).

## Rules

1. **No theme's name in the code.** The shell, the session and the compositor
   ask for a theme value or a feature's variant, never which theme runs. The
   test `TestNoThemeInTheCode` checks it. A look goes into the theme; a
   different behaviour is a variant.
2. **Every variant works with every theme.** It takes its colours, fonts and
   sizes from the theme and has a plain fallback for each value a theme may
   lack. Try it with `plain`.
3. **Off means gone:** no icon, no key, no gesture, nothing loaded.
4. **One pull request per feature**, with its `feature.toml`.
5. **No artwork of others in the repository.** A variant that needs some says
   `requires_theme`, and is offered only once that theme was imported.

## What is a feature, and what is not

Not everything new needs a choice. Two questions decide:

- **Would somebody want it in one desktop and not in another?** Because it
  belongs to a time (Notification Center before 10.8), or because it is a
  matter of taste (window snapping, animations, how folders open). Then it is
  a feature, with variants, and each theme's config picks the ones that suit
  it.
- **Is it simply better, whatever the desktop looks like?** Unlocking with a
  fingerprint, a settings pane, a program resting in the background, a repair.
  Then it is part of Mavernix, with an ordinary setting if it needs one, and
  takes its looks from the theme like everything else.

## Setups or System Preferences

Each choice should have one obvious place:

- **System Preferences** is about the computer and the person at it: screens,
  sound, network, power, keyboard, pointer, programs. The same in every setup.
- **Setups** is about what makes one desktop different from another: how
  windows, the Dock and the overview behave, and what programs look like.

Icons are a setup's own: the icon themes, and the icon and name given to single
apps (Setups, Icons). "Use Icons From…" copies those of another setup. In
System Preferences, App Icons & Names and App Style only lead to Setups.

Some habits are in both, because people look for them in either: the Dock's
size, magnification, hiding and badges, what a click on an icon or a double
click on a title bar does, what Quit closes. Both places change the same value,
and it holds in every setup. A setup may still bring a value of its own; it
holds until the user picks one.

A new setting is shared if it is about the computer or a habit, and a setup's
own if it is a look or belongs to a time (a feature with `usual_from`).

## A feature

A folder in `src/shell/features/` with a `feature.toml`. The Setups window
shows it by itself.

```toml
api = 1
title = "Notification Center"
summary = "Keeps the notifications you missed."
area = "Notifications"          # the heading it stands under
since = "10.8"                  # the Mac OS X version it is from (optional)
default = "list"

[brings]                        # goes away with it when it is off
panel_items = ["notifications"]
actions = ["notification_list"] # shell actions, with their keys and gestures

[variants.off]
title = "Off"
off = true

[variants.list]
title = "List"
file = "List.qml"

[variants.today]
title = "Today view"
since = "10.10"
file = "TodayView.qml"
```

Each variant has exactly one of these:

| Key | Meaning |
| --- | --- |
| `file` | A QML file beside the `feature.toml` that is loaded in the feature's place in the shell. |
| `off = true` | Nothing is loaded. |
| `set = { window = { snap_keys = false } }` | Ordinary settings from [configuration.md](configuration.md). No code is needed, and the Settings window stays in step. A feature with `set` variants needs no `default`: the settings say which one holds. |

Titles and summaries may use the setup's words, as in `{string:app_grid}`.

`requires_theme = "NAME"` hides a variant until that theme is there.

`needs` says what a variant does nothing without. The Setups window greys it
out and shows why; the shell does not check it.

```toml
needs = { features = { full_screen = "desktop" } }        # or a list of variants
needs = { theme = { "dock.shelf.shape" = "slab" }, because = "This theme's Dock has no glass." }
```

`usual_from = "10.8"` marks what Macs did as they came from that version on,
until another variant's. A variant that came back has a list. A new setup can
behave as such a version ("Behaves as" in the Setups window). Leave it out where
Macs left it to the user, such as the Dock's magnification. `since` is only
shown: when there first was such a thing.

### A new place in the shell

A feature with `file` variants needs a place where they run, once, in
`shell.qml`:

```qml
FeatureSlot {
    id: notificationCenter
    feature: "notification_center"
    features: features
    given: ({ settings: shell.settings, banners: banners, choices: userChoices,
              screen: Qt.binding(() => shell.mainScreen) })
}
```

Every variant gets the properties in `given`, and has the functions the shell
calls. For `notification_center` those are:

| | |
| --- | --- |
| given | `screen`, `settings`, `banners` (`kept`, `dismissAll()`, `doNotDisturb`, …), `choices` (`value(table, key)`, `set(table, key, value)`) |
| asked of it | `toggle()` and `showing` |

`import qs` gives a variant the shell's own components, such as `Fill` and
`NotificationEntries`. If its file has an error, the default variant runs
instead and `login.log` says why.

### A variant of one's own

Without touching Mavernix: a folder in `~/.config/mavernix/features/` whose
`feature.toml` adds to a feature that is there. It is read at the next login
or `mavernix-switch`.

```toml
api = 1
variant_of = "notification_center"

[variants.mine]
title = "Mine"
file = "Mine.qml"
```

A whole new feature there can only have `set` variants. One with files needs a
place in the shell, so it is left out, and `login.log` says so; something new
with QML of its own is an [extension](extensions.md).

Its QML runs with all the rights of the shell, so take one only from
somebody you trust.

## A setup

A desktop config (`data/config/NAME.toml`, or
`~/.local/share/mavernix/config/NAME.toml`) with a `[setup]` table. It says
only what differs from the config it is based on:

```toml
based_on = "sea-lion"

[setup]
title = "Sea Lion Remix"
description = "The look of 10.9 with the Today view of 10.10."
order = 12                      # its place in the gallery

[features]
notification_center = "today"

[dock]
magnification = true
```

`behaves_as = "10.6"` in `[setup]` lays the variants usual in that version
(`usual_from`) under the setup's own settings. They are looked up each time,
so a feature that comes with a later Mavernix also starts as it was then.

A setup is offered only if its theme is installed. A config that is
`based_on` a setup and has no `[setup]` table is another appearance of it,
like the dark one.

**New Setup…** in the Setups window writes such a file: on a theme that was
imported, with its dark look beside it (`my-NAME.toml`, `my-NAME-dark.toml` in
`~/.local/share/mavernix/config/`). The setup `plain` is for the time before
the first import and is not shown after it.

A setup can borrow a part of its look from another theme that is installed
(Setups, Parts):

```toml
[parts]
window_buttons = "snow-leopard"   # a theme's name; "" for its own theme's
dock = "mojave"
menu_bar = "mojave"
menus = "mojave"
```

The part comes with its pictures, sizes and spacing. Which side the buttons are
on stays the setup's own, and so do the icons in the Dock. A dark look takes the part from that theme's dark
look, if it has one. If the theme is missing, the setup's own part is used. The
session puts the mix together in one folder (`find_theme()` in
`src/session/themes.py`), so whatever reads a theme needs to know nothing of
it. `PARTS` there lists what can be borrowed.

What the user changes is kept per setup, in `~/.config/mavernix/NAME.json`;
"Restore" takes those changes back, one feature's or all. What is about the computer and not the look
(keyboard, pointer, screens, power, the Dock's programs, size and habits:
`SHARED_TABLES` and `SHARED_KEYS` in `src/session/user_choices.py`) goes along
from one setup to the next.

## A setup for others

**Export…** writes a setup as a file, **Import…** in the gallery adds one
(`src/session/share_setups.py`). It is a `setup.toml`; with the user's own icon
pictures, which the export asks about, a zip archive of it and a folder
`icons/`.

- In it: the features, the look settings in `PORTABLE`, the names of the themes parts are borrowed from, words, `behaves_as`,
  icons and names of apps. Every `set` key of a feature goes along by itself; a
  new setting that is no feature's needs a line in `PORTABLE`.
- Not in it: what is about the computer, anything that names a program,
  the user's own desktop picture, icon themes and variants of one's own (only
  their names). A picture from an imported theme is named, not copied.
- An import takes nothing else either, whatever the file says, since it comes
  from somebody else.
- A missing theme, a damaged file or one from a newer format ends the import
  before anything is written. Smaller gaps are listed, with what is used
  instead, and the user decides. Then the session's scripts try the setup in a
  folder of its own; only one that would start is added.
- It is always a new setup, with its dark look if the theme has one. Its
  pictures are in `~/.local/share/mavernix/setup-icons/NAME/`.

**Export Icons…** and **Import Icons…** under Icons do the same for the icons and
names of apps alone (`holds = "icons"`). They go into any setup, on top of what
it has; a whole setup's file gives its icons there too.

## Words

The names of a few things are in one table, and texts refer to them:

```toml
[strings]
about_computer = "About This PC"
trash = "Trash"

[dock.words]
empty_trash = "Empty {string:trash}"
```

The Setups window changes them for each setup, or loads them from a file with
lines like those under `[strings]`. This is not a translation system.
