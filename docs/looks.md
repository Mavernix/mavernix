# Looks

A *look* is something the Theme Installer can make: one or more themes, plus the desktops that use them, built from an installer the user provides. Each look is a folder in `src/apps/theme-installer/backend/looks/`:

```
looks/sea-lion/
  look.toml          what the window says about it, how its installer is recognised, what it installs
  needed-files.txt   the files taken from the installer, each with its SHA-256
  sea-lion.toml        its desktops (configs), installed into ~/.local/share/mavernix/config/
  sea-lion-dark.toml
```

`snow-leopard/` also shows a look with scripts of its own (`make_snow_leopard_theme.py`, `make_snow_leopard_cursors.py`).

## look.toml

```toml
name = "Sea Lion"
description = "Window frames, panel and dock, … in a classic look, light and dark."
source = "the OS X 10.9.5 installer"             # named when a disk image is the wrong one
drop_hint = "Install OS X Mavericks, its InstallESD.dmg, or a disk image made from them"
licence_note = "…"                                 # optional, about the artwork; the window does not show it

themes = ["sea-lion", "sea-lion-dark"]                 # what the import makes
desktops = ["sea-lion", "sea-lion-dark"]               # configs next to look.toml; "Use" switches to the first one

recognise = ["BaseSystem.dmg", "Packages/Essentials.pkg"]   # files inside a dropped image
wrapped_in = "InstallESD.dmg"                      # or inside this file in the dropped image, one level deeper
inside_program = "Contents/SharedSupport/InstallESD.dmg"    # where the image is when a program folder is dropped

version = "10.14"                                  # optional: refuse an installer of another version
must_have = [["…/A.car"], ["…/B.car", "…/C.car"]]     # optional: refuse one without A, or without both B and C

[[decode]]                                         # reads one of Apple's artwork files; in this order
what = "the shared artwork"                        # shown as "Reading …"
tool = "sartfile.py"
file = "System/Library/…/SArtFile.bin"             # in the installer (also in needed-files.txt)
into = "{work}/artwork/sartfile"
optional = false                                   # optional: true skips it if the file is missing

[[make]]                                           # makes the themes from what was read; in this order
stage = "theme"                                    # the step the window shows: theme, icons, cursors, sounds, dark or double-size
what = "Window frames, the panel, the dock, menus and the programs"
tool = "make_theme.py"
arguments = ["{work}", "{themes}/sea-lion"]        # {work}: the unpacked and read files; {themes}: where the themes go
```

`wrapped_in` and `inside_program` are optional. An install disc with a volume for PCs and one for Macs, such as Mac OS X 10.6's, is listed with both: the Mac's as one file named after its partition, so `wrapped_in = "Mac_OS_X.hfs"` finds it.

Where the files are inside the installer, if not where 10.9 has them, is said with `part_order` and `[parts]`. A part is a package (`.pkg`) or a disk image (`.dmg`):

```toml
part_order = ["BaseSystem", "Essentials"]

[parts]
BaseSystem = "System/Installation/Packages/BaseSystem.pkg"
Essentials = "System/Installation/Packages/Essentials.pkg"
```

A `tool` is a Python script in the look's own folder or, if there is none of that name, in `backend/`. A look's own script can import the ones in `backend/`. So a new look needs no change to the importer.

When you drop a file on the Theme Installer, it checks it against every look's `recognise` list. That takes a second or two, because it only needs the image's list of files.

## Pictures at double size

An older system's pictures come in one size only, and would be soft on a dense screen. As a last step, `enlarge.py` makes an `@2x` picture for each that has none:

```toml
[[make]]
stage = "double-size"
what = "Pictures for dense screens"
tool = "enlarge.py"
arguments = ["{themes}/NAME/images", "--repeating", "stripes.png"]
```

Textures are named after `--repeating`, so that they still join themselves. What can be drawn from measurements instead, such as lines, stripes and plain shapes, is better drawn in both sizes by the look's own script: `enlarge.py` leaves pictures alone that already have an `@2x` version.

## Checking the installer

`needed-files.txt` lists every file the look takes, with its SHA-256. The import checks each file as it comes out of the installer:

- If a file is missing, the import stops.
- Some files are read by position: the look's generators rely on picture numbers, offsets or symbols in them (see `DECODED_BY_POSITION` in `installer_image.py`). If one of those differs, the import stops too, because the same numbers would point at other pictures.
- Any other file that differs is used as it is. The last page tells you how many differed.

`python3 import_theme.py fingerprint SOURCE` prints `needed-files.txt` with the checksums from another copy of the installer. The list only holds checksums, so you can share it without sharing any of the installer's files.

## Reading the installer

7-Zip reads the whole disk image every time it opens one, even just to list it. For OS X 10.9's 5.3 GB InstallESD.dmg on a slow disk, that's minutes. So the import opens the image as few times as it can:

- The list of files it reads to recognise a dropped image is kept in `~/.cache/mavernix/listings/`, keyed by the image's path, size and change time. Only the newest four are kept. The import uses this list instead of listing the image again.
- The parts the look needs are copied out together in one pass. Then the import pulls their files out and deletes the parts one by one. This needs enough free space in `~/.cache` for all of those parts at once (4.4 GB for Sea Lion).

The window reads the dropped file alongside its other work and shows that it's doing so. If you choose another file in the meantime, that one replaces it.

## The log

Everything the Theme Installer does goes into `~/.cache/mavernix/theme-installer.log` (it honours `$XDG_CACHE_HOME`). That includes the check of the computer, each file it reads and what it makes from it, every stage of an import (including the part in the sandbox), the error output of the back end and its tools, and switching to the new desktop. When something fails, the window tells you where the log is.

## Not yet

The generators (`make_theme.py`, `make_mojave_theme.py`) each make a whole theme, and Mojave's borrows from Sea Lion's. Snow Leopard's starts from the whole of Sea Lion's and says only what is different. What the three share could now move into a common part.
