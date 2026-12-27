# Finder for Mavernix

A Qt file manager drawn to match the OS X 10.9 Mavericks Finder, with a dark
appearance styled after the other Mavernix dark apps. It installs as its own
launcher next to Nautilus and doesn't change your default file manager.

| Light | Dark |
|---|---|
| ![light](docs/light.png) | ![dark](docs/dark.png) |

## Build and install

You need Qt 6 (or Qt 5.15) with the Widgets module, plus CMake.

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-base-private-dev libwayland-dev libwayland-bin pkg-config qt6-multimedia-dev gstreamer1.0-plugins-good gstreamer1.0-libav libqt6svg6 qt6-image-formats-plugins desktop-file-utils
```

```bash
cmake -S mavernix-finder -B mavernix-finder/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
```

```bash
cmake --build mavernix-finder/build -j
```

```bash
sudo cmake --install mavernix-finder/build
```

Or run `sh mavernix-finder/install.sh`, which does all of the above and makes
Finder your file manager:

- folders opened by any app, the desktop or `xdg-open` open in Finder;
- "Show in Folder" / "Open Containing Folder" in browsers and other apps
  (the `org.freedesktop.FileManager1` D-Bus service) opens Finder with the item
  selected. A small background copy starts at login so Nautilus can't claim it;
- launching Finder again reuses the running copy.

To go back to Nautilus: `sh mavernix-finder/install.sh --restore-nautilus`.

## Finder owns the desktop (Mavernix menu bar)

As on a Mac, while no window is active the menu bar shows Finder's menus
(Finder, File, Edit, View, Go, Window, Help). New Folder and Paste act on the
Desktop, and the Go menu opens windows. Finder's background copy publishes
these menus over D-Bus (`org.mavernix.Finder`,
`/org/mavernix/Finder/DesktopMenu`). The Mavernix shell needs a small change
to show them:

```bash
sudo python3 mavernix-finder/shell-patch/apply.py
```

It keeps backups and restarts the shell; `--undo` puts the originals back. A
Mavernix update that replaces the shell files undoes it, so run it again.

Finder also puts a **Macintosh HD** icon on the desktop that opens the startup
disk (Preferences > General > "Show these items on the desktop: Hard disks").
Change its icon in System Preferences > App Icons ("Macintosh HD"), or in
Finder's Preferences > General > "Macintosh HD icon"; the App Icons choice
wins. The new icon shows on the desktop, in the title bar and the path bar.

To restart the shell and Finder's background copy without logging out:

```
mavernix-restart-shell          # or --shell to leave Finder running
```

## Copy progress

While copying, moving, compressing or extracting, the status bar shows the
percentage and time left. Click it for a popover with each job: the file being
worked on, a progress bar, bytes done, speed, time left, the list of items
(ticked when done) and a stop button. Stopping removes the half-copied file,
the half-made archive or the half-extracted folder.

Compress follows zip's per-file and per-megabyte output. Extract compares the
bytes written so far with the archive's own listing (`unzip -l`, `7z l`,
`unrar l`, `tar -tvf`).

## Open and Save panels for every app

Finder's Mavericks Open and Save panels (sidebar, icon/list/column views,
folder pop-up, search, Format pop-up, New Folder) replace the GTK file dialog
through xdg-desktop-portal. `install.sh` sets it up for your account:

- the portal sends file dialogs to Finder (`~/.config/xdg-desktop-portal/portals.conf`;
  every other portal stays as it was);
- Firefox, Zen, LibreWolf, Floorp and Waterfox profiles get
  `widget.use-xdg-desktop-portal.file-picker = 1` (restart the browser);
- GTK and Electron apps are asked to use the portal from the next login.

The Save panel has Mavericks' **Tags:** field under "Save As:". Type a tag and
press Return (or a comma), or pick one of Finder's colour tags from the list.
Backspace removes the last tag. Finder adds the tags once the app has written
the file, and adds them again if a save replaces the file within ten minutes.

The panels have File, View and Go menus like a Finder window (on Mavernix's top
bar, else at the top of the panel): views, Arrange By, Show Hidden Files and
the usual places. Right-click the file list for the same view options, and
click a column header to sort.

Undo with `sh install.sh --restore-dialogs`. Flatpak apps use the portal
already. In the panel: `/` or `~` (or Ctrl+Shift+G) goes to a folder,
Ctrl+Shift+. shows hidden files, Ctrl+1/2/3 switch views, and files the app
can't open are greyed out. `mavernix-finder --pick open|save|folder` shows a
panel from scripts and prints the choice.

App Grid at Launchpad's size (icons and spacing follow the screen, as on a
Mac): `sudo python3 shell-patch/app-grid-size.py` — add a number to adjust
(`1.15` bigger, `0.9` smaller), `--undo` for the theme's sizes. The prebuilt
package's `install.sh` does this for you (at the size you picked last), and
installs an apt/pacman/dnf hook that puts it and the dock light back after a
Mavernix update replaces the shell files.

Window menu listing the active app's open windows (from
ClaireLostHerPhone/mavernix@43c2397, fixed): `sudo python3 shell-patch/window-menu.py`,
`--undo` to remove.

Finder's light in the Dock stays on, as on a Mac (Finder always runs; the
Dock otherwise lights a program only while it has a window open):
`sudo python3 shell-patch/dock-finder-dot.py`, `--undo` to remove. The
prebuilt package's `install.sh` does this for you.

To have the desktop show "Desktop" and its own menus instead of Finder's:
`sudo python3 shell-patch/desktop-menus.py` (`--finder` switches back).

If the menu bar shows only "Finder" on the desktop, run
`mavernix-check-desktop-menu` and look at what it reports.

## What follows your theme

The window chrome (title bar, toolbar, sidebar, list, path and status bars) is
drawn by the app so it matches Mavericks pixel for pixel. Everything else comes
from the desktop:

- **Icons**: file, folder and app icons come from your desktop's icon theme
  (GNOME's `icon-theme` setting, or `~/.config/gtk-3.0/settings.ini`), including
  themes in `~/.icons` and `~/.local/share/icons`. Icon themes are SVG, so Qt's
  SVG plugin must be installed (`libqt6svg6`); `install.sh` installs it.
- **Light and dark**: in Automatic mode it follows `color-scheme`
  (`prefer-dark`), a GTK theme whose name contains "dark", Qt's colour scheme,
  or the palette. It switches live when you change the Mavernix theme.
- **Fonts**: Lucida Grande when it's installed, otherwise the desktop font.
- **Menus and dialogs**: these use your Qt style, including the App Style
  setting "Qt programs drawn in the desktop's look".

You can override the appearance from the gear menu (Appearance > Automatic /
Light / Dark), with `--light` or `--dark` for one run, or with
`MAVERNIX_APPEARANCE=dark`.

## Features

- Icon, List, Column and Cover Flow views (Ctrl+1–4). In icon view, the
  status-bar slider sets the icon size.
- The Mavericks menu bar: Finder, File, Edit, View, Go, Window and Help. It
  goes into the desktop's global menu bar when there is one, otherwise it sits
  at the top of the window (Preferences > Menu bar).
- Mavericks-style menus and a right-click menu laid out like 10.9: Compress,
  Share, Quick Look, Tags with the colour row, Services, plus Cut/Copy/Paste,
  Open With, Run / Run in Terminal, Extract Here / Extract To… and New Document.
- A toolbar button for New Folder, Text Document, Empty File and anything in
  your Templates folder.
- Spring-loaded folders: while dragging, hold an item over a folder (or a
  sidebar place) and it opens so you can drop deeper. Turn this off or change
  the delay in Preferences > General.
- Tabs (Ctrl+T, Ctrl+W, Ctrl+Tab), Move Tab to New Window, Merge All Windows,
  back and forward, Recent Folders, and a clickable path bar.
- Sidebar with Favorites (drag folders in, drag favorites to reorder), Devices,
  connected servers and Tags. Devices lists every drive and partition, mounted
  or not: USB sticks, SD cards, discs and your other internal drives. Clicking
  one mounts and opens it; Eject unmounts it and powers off a removable drive
  (udisks2's `udisksctl`, else `gio`).
- Get Info with Mavericks' panes: tags, comments, Open with (and Change All…),
  preview, and editable permissions for owner, group and everyone, including
  "Allow executing file as program" and "Apply to enclosed items".
- Executable scripts ask whether to Run, Run in Terminal or Display them.
- Undo (Ctrl+Z) for Move to Trash, moves, renames and newly made items.
- Hidden files are drawn faded when shown (Ctrl+Shift+. or Ctrl+H).
- Search of the current folder or "This Mac" (your home folder).
- Smart Folders: File > New Smart Folder (Ctrl+Alt+N), or Save in a search's
  scope bar, saves a search (name contains, kind, tag, last modified, where to
  look) as a sidebar item such as "All PDFs in Documents". It checks again
  every few seconds and after file operations, so it stays up to date.
  Searches are saved as `.savedSearch` files in
  `~/.local/share/Mavernix/Saved Searches`. To edit one, right-click it in the
  sidebar.
- Phones, handhelds (Android, such as an AYN Thor), cameras and iPhones show
  under Devices when plugged in (MTP, PTP and AFC through gvfs: the installer
  adds gvfs-backends and gvfs-fuse). Click to open, Eject to unmount. On the
  device, choose "File transfer" for USB.
- Disk images: double-click an `.iso`, `.img`, `.raw` or `.dmg` to mount it
  under Devices, like a `.dmg` on a Mac (udisks2's `udisksctl loop-setup`; ISOs
  mount read-only). Eject unmounts it and detaches it.
- All My Files, built from your recently used documents.
- Applications shows `.desktop` launchers by name and icon, and opens them. App
  icons come from your icon theme the way the dock shows them, even for
  launchers that point at their own icon file.
- Quick Look (Space), Duplicate, Make Alias, Show Original and Compress.
  Songs and movies play in Quick Look (with a controller to pause and scrub)
  and from the play button in column view's preview, as in Mavericks.
- Convert (File menu and right-click): pictures to PNG, JPEG, HEIC, TIFF, GIF,
  BMP, WebP or PDF; PDFs to page pictures, text or Word; text and Markdown to
  PDF, HTML, ODT or Word; office documents, spreadsheets and slides between
  their formats and to PDF (LibreOffice); audio and video to MP3, AAC, AIFF,
  WAVE, FLAC, Ogg, MP4, MOV, WebM or an animated GIF (FFmpeg). The new file
  goes next to the original, in the progress popover like a copy, and Undo
  takes it away. From a script: `mavernix-finder --convert png *.heic`.
- Extract Here and Extract To… for zip, rar, 7z and tar (.tar.gz, .tgz, .tar.bz2,
  .tar.xz, .tar.zst) archives, asking for the password when an archive has one.
  One top-level item lands as is; more go in a folder named after the archive.
  If that name is taken, Finder asks as when copying: Merge (folders), Keep
  Both, Replace or Stop.
- Copying or moving a folder onto one with the same name offers Merge (keeps
  everything in both; a file in both is replaced by the incoming one, the old
  one goes to the Trash), Replace or Keep Both.
- The Trash opens from the Dock or anywhere that asks for `trash:///`.
- Copy, cut and paste work with Nautilus and Dolphin. Drag and drop moves within
  a disk and copies across disks; hold Ctrl to copy.
- Move to Trash (Delete), Put Back, and Empty Trash (Ctrl+Shift+Backspace).
- Finder colour tags, stored as `user.xdg.tags` so KDE and GNOME tools see them.
- Image thumbnails, shared with the freedesktop thumbnail cache. Songs show
  their album covers (embedded in MP3, FLAC, M4A, Ogg and Opus files, else a
  cover.jpg or folder.jpg beside them).
- Cover Flow as in Mavericks: a black stage with a glossy floor, side covers
  turned in perspective, covers that glide into place, and a scroller to drag.
- Connect to Server (Ctrl+K) for smb, sftp, ftp and WebDAV, through gio.
- View Options (Ctrl+J): text size, sort, columns, relative dates, Calculate
  all sizes (list view shows folder sizes, worked out in the background,
  instead of "--"), icon preview, folders on top. Preferences (Ctrl+,): new-window folder, tabs,
  appearance, sidebar items, file extensions and more.
- Finder Help (F1) lists every keyboard shortcut.

## Window options

The app draws its own traffic lights, rounded corners and shadow. This needs a
compositing window manager, which Mavernix has.

- `--no-shadow` draws a square window, for sessions without a compositor.
- `--system-titlebar` lets the window manager draw the title bar instead.

To make either permanent, set `Window/Shadow=false` or
`Window/SystemTitleBar=true` in `~/.config/Mavernix/Finder.conf`. The same file
also holds `Sidebar/RootDiskName` (default "Macintosh HD") and
`Sidebar/ApplicationsPath` (default `/usr/share/applications`).
