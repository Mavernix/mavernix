# Changelog

## Unreleased

### Added

- Snow Leopard: the Theme Installer makes a theme and a desktop from a disk image of the Mac OS X 10.6 install disc, with Aqua buttons, the translucent menu bar and the glass Dock. It behaves as 10.6 did.
- Setups: a window with whole desktops to switch between, each with changes of its own. Build your own on a theme you imported, pick what it does feature by feature, and go back to the original, whole or one feature at a time.
- Eight more features to pick per setup: badges, hiding, window reflections and the click on the front app's icon in the Dock, the translucent menu bar, the search field above the apps, what Quit closes, and shaking the mouse to find the pointer.
- A window that goes full screen gets a desktop of its own, as on macOS from 10.7, to swipe to and from; it is named after its program in the window overview. Each setup can also keep it over the desktop it is on.
- A new setup can start with the habits of a version from 10.5 to 10.14, whatever its theme looks like: no Notification Center in 10.6, for one. It keeps them when a later Mavernix brings more features.
- A setup can borrow parts of its look from another theme you imported: the window buttons, the Dock, the menu bar and the menus. Pick them in Setups, Customize…, Parts.
- Setups can be shared: Export… writes one to a file, with your own icon pictures if you like, and Import… adds one. A file never brings commands or shortcuts, and what is missing on your computer is listed before anything is added.
- Every setup has its own icons: the icon themes, and the icons and names of single apps, now under Icons in Setups. Take over those of another setup with Use Icons From…, or save them to a file of their own with Export Icons…
- A setup you changed can be had once more as its theme brought it, beside your own: New From Original… in Setups.
- What a theme cannot do, such as reflections in a Dock without glass, is grey in the Setups window, with the reason.
- Do Not Disturb in the plain Notification Center: scroll the list down to its switch. Banners stay away, notifications are kept, and the icon in the menu bar is faint meanwhile.
- The Notification Center opens in front of a full-screen window.
- Fixed: the first page of the Theme Installer ran over its buttons. It now only lists the looks and whether each is installed, and scrolls when there are more than fit.
- Fixed: some mice could not scroll the shell's lists.
- The title bar of any Qt program runs on into its tool bar, without a line between them. Before, only listed programs had that.
- The green button zooms the window or takes it to full screen, as each setup picks; with Alt held it does the other. The menu bar over a full-screen window has a button that leads back.
- Over a full-screen window, the menu bar and the Dock come out when the pointer reaches their edge (never over games), and the app grid and window overview open in front of it.
- Folders in the app grid: drop one app on another. They open as a drawer between the rows, as on OS X 10.9, or in front of the apps, as on macOS 10.14; each setup picks one, or none.
- The app grid keeps your own order: drag an app to its place, to the screen's edge for the next page. Or have it by name.
- Badges: the Dock shows the number of unread messages on a program's icon, for programs that report one.
- The Notification Center can be off, a list, or have a Today view with a calendar, a calculator and a world clock (from Darwinism, by Davit-2100).
- Window snapping can be off, or work with the keys only.
- The names of a few things, such as "About This PC", can be changed in Setups or loaded from a file.
- Packages for Ubuntu 26.04 (packaging/ubuntu).

### Changed

- App Icons & Names and App Style moved from System Preferences to Setups. Your icons and names go to every setup you have, and from then on each keeps its own.
- Every setup keeps its settings in a file of its own. The keyboard, the pointer, screens, the Dock's programs, size, magnification and hiding, the items in the menu bar and the like are the same in all of them, whether you change them in System Preferences or in Setups.

### Fixed

- A message with markup in it could have the Notification Center fetch a picture from the network. Messages are now shown as plain text.
- Do Not Disturb stays on when you switch to another setup, until you log out.
- The Dock's glass could be missing after login until the pointer was over it.
- Window snapping, shortcuts and other window settings take hold at once even when your programs use up all of Linux's file watchers. Before, such a session kept them as they were at login.
- Minimizing a window no longer ends the session on a machine without OpenGL, such as some virtual machines.
- Of two settings changed right after each other, the first could be left standing.
- The shell used up over half of the file watchers the system allows a user, one set for every place with icons; it now needs one.
- Themes can lay a repeating picture, such as stripes, over menus, dialogs, bars and the Dock, not only over title bars.
- A theme can have more than one window frame, such as a metal one, and the config says which programs' windows take it.
- Dock labels without a bubble, and a default button that pulses, for themes that want them.
- "Open With" in Dolphin and other KDE programs lists the installed programs without Plasma too; the list was empty.

## 0.8.2 (2026-12-13)

### Fixed

- The App Store's apps show your system's icon for their kind of program (a text editor, a terminal, a calendar ...) where the theme has no Apple icon for them, not one drawn for them.

### Added

- An App Store listing can name more icons to fall back on (`fallback_icon_names`; docs/app-store.md).
- iCal (from the App Store) offers its Mountain Lion design again, with leather and torn-off pages.

## 0.8.1 (2026-12-13)

### Fixed

- The App Store's apps draw with Apple's own pictures where 0.8.0 left them blank or drew stand-ins: Mail's mailboxes, marks and toolbar, Preview's toolbar, Font Book's sidebar, view buttons and font check, Notes' paper, Activity Monitor's Quit and Sample buttons, and iCal's leather in its Mountain Lion design. The Sea Lion themes cut them from your Mavericks installer, the Mojave themes cut Mojave's from your Mojave installer.
- The App Store's apps wear Apple's icons in the App Store, the Dock and the app grid: TextEdit's, Mail's, Calendar's for iCal and so on, from the installer you imported. Without them, each app shows an icon of its own, not a plain program.
- The App Store's apps show up with the Mojave theme too, not only with Sea Lion.

A theme you already have gets the pictures and icons with a new import, which the Theme Installer offers. Log out and back in once after updating.

### Added

- An App Store listing can name its icon in the icon theme (`icon_name`), so the theme's icon shows where it has one and the listing's where it doesn't (docs/app-store.md).

## 0.8.0 (2026-12-13)

### Added

- Ten apps made for the Sea Lion look in the App Store, by TJDownchurch (GPL-3.0-or-later, from [mavernix-apps](https://github.com/Mavernix/mavernix-apps)): TextEdit, Activity Monitor, Font Book, Stickies, Notes, iCal, Mail, Terminal, QuickTime Player and Preview. They show up once the Sea Lion theme is imported.
- The App Store can offer many apps from one repository, the way it offers extensions (`apps_repository` under `[app_store]`; docs/app-store.md).
- An app can say which theme it needs (`requires_theme`), and the App Store leaves it out until that theme is installed.
- The Sea Lion themes carry Mavericks' own toolbar buttons for TextEdit, Activity Monitor, Font Book and Preview, cut from your installer. A Sea Lion theme you already have gets them with a new import, which the Theme Installer offers.

Log out and back in once after updating.

## 0.7.1 (2026-12-10)

### Fixed

- At scales that don't divide the screen evenly, such as 150% on a 2560×1600 screen, no stray line shows along the bottom and right edges.
- In Mojave, an icon dragged off the Dock goes up in Apple's poof cloud, not in squashed grey slices. A Mojave theme you already have plays its placeholder correctly, and the Theme Installer offers to import it again for the real cloud.

Log out and back in once after updating.

## 0.7.0 (2026-12-10)

### Added

- A new look, Mojave, light and dark, built from your own macOS 10.14 Mojave installer (an .iso, InstallESD.dmg or Install macOS Mojave.app): its San Francisco fonts, wallpapers, icons, cursors and sounds, its Spotlight, lock screen, volume display and Notification Center banners.
- The Apple menu has Dock, Recent Items and Force Quit… (Alt+Super+Esc). Force Quit asks before it quits a program.
- Mission Control follows three- and four-finger trackpad swipes, keeps windows in their places, and shows a window's title on hover. The icons under the windows can be turned off. In Mojave, the Spaces bar stays small until the pointer is over it.
- Two-finger scrolling on a trackpad keeps going after the fingers lift, in programs that don't do it themselves (Qt, Electron and X11 programs).
- Minimize windows into application icon: Settings, Dock & Menu Bar (toggleable, off by default).
- The brightness keys show a display and no longer need brightnessctl. The media keys reach players without playerctl.
- The Dock bounces programs started from the app grid, the search, folders and the menu bar. A folder's fan holds up to 16 items.
- GTK programs that draw their own title bars get the look's traffic lights, on the left. GTK 4 and libadwaita programs get the look's controls and colours.
- Notification banners play the look's notification sound, and GTK and KDE programs use the look's sounds.

### Fixed

- GTK 4 programs had half-drawn buttons, checkboxes and sliders in Sea Lion.
- Dragging something over the Dock or the desktop no longer freezes the shell.
- Mission Control opens faster, and its gestures no longer stutter or blink.
- Blurred surfaces no longer have hollow edges, and no blur stays behind on the screen.
- Dock labels are no longer cut off when an icon bounces with magnification on.

Log out and back in once after updating.

## 0.6.2 (2026-11-08)

### Added

- Pick the icon theme in Settings, App Style: one for programs, and one for the Dock, the menu bar, the app grid, the program switcher and the search. KDE programs follow it too, and the list marks the themes Plasma and GNOME use.
- Another theme at night, such as Sea Lion Dark after Sea Lion: Settings, Theme, Schedule (toggleable, off by default). A banner says so a few minutes before, and a click on it changes at once. It waits while a full-screen window is in front.
- The journal says when a program with a window closes or is cut off: `journalctl --user -t mavernix-compositor` (toggleable in the config, on by default).
- Programs started from the Dock, the app grid and the search run as their own services, and the journal says how each one ended: `journalctl --user -t mavernix-programs` (toggleable in the config, on by default).
- The end of each session's logs goes to the journal, and the last session's logs stay next to the new ones as previous-session.log and previous-login.log.

### Fixed

- A maximized browser's video no longer leaves full screen at once when the Dock reflects windows.
- Closing a window no longer crashes the shell, and a shell that crashed comes back with the desktop's look.
- The minimize effect lands on the window's own Dock tile, not half a tile beside it.

Log out and back in once after updating.

## 0.6.1 (2026-11-06)

### Added

- Press Down in the program switcher to choose one of the marked program's windows, latest first; Up goes back to the programs: Settings, Windows (toggleable, on by default).

### Changed

- The program switcher switches sooner, both on a quick Super+Tab and when you let go of Super.
- With many programs open, the switcher's icons get smaller so the plate fits on the screen.

### Fixed

- A quick Super+Tab right after closing the switcher with Escape no longer leaves it open.
- The pointer resting where the switcher appears no longer takes the mark from the keyboard.
- Plugins in ~/.config/mavernix/wayfire.ini are now added to the desktop's own instead of replacing them.

Log out and back in once after updating.

## 0.6.0 (2026-11-06)

### Added

- Variable refresh rate per screen, for screens that support it: Settings, Displays, For full-screen games or Always (toggleable, off by default).
- Screens can be turned off: Settings, Displays (toggleable, on by default).
- The built-in screen can turn off while the lid is closed and another screen is connected: Settings, Energy Saver (toggleable, off by default).
- Quit can close all of a program's windows, as on OS X: Settings, Windows (toggleable, off by default). A new shortcut, Quit the Program, always does.
- A click on the front program's Dock icon can minimize its window: Settings, Dock & Menu Bar (toggleable, off by default).
- Shake the pointer to find it, with a slider for how hard you have to shake: Settings, Mouse (toggleable, off by default).
- Pasting with the middle button: Settings, Mouse (toggleable, on by default).
- X11 programs can be drawn sharp on scaled screens: Settings, Displays (toggleable, off by default).
- Programs can be hidden from the app grid: right-click one there, or App Icons & Names.
- A pressed notification brings its program to the front, and a banner swiped to the right goes into the notification list.
- Sliders for the menu bar's transparency, the blur, the Dock's reflections, how long banners stay, how close windows snap, and how far outside a window it can be resized.
- Each Settings pane has Restore Defaults, and Reset All Settings puts everything back (your old settings are kept in a backup file). Both ask first.
- Right-click the Dock for Reset to Original Size.
- Wayfire settings of your own go in ~/.config/mavernix/wayfire.ini.

### Fixed

- Games under Proton, Wine and SDL now open on the screen with the menu bar and offer its resolutions.
- Full-screen games now open on the screen they ask for.
- Games in borderless full screen now fill the screen.
- Steam no longer sticks to the pointer after it shows itself again.
- X11 programs such as Qt applications now show their menus in the menu bar.
- Steam's games now show their own name and icon.
- .icns and .ico pictures chosen as an application's icon no longer look low-res.
- X11 programs' menus no longer open and close like windows.
- X11 GTK programs now get the theme's font and pointer.
- Sea Lion's F3, F4 and F11 no longer go to every X11 program, only to full-screen windows and to Steam's and Minecraft's games. Settings, Keyboard brings back the old way.
- The notes under Settings' checkboxes now say in one sentence what they change and what you get.
- A shell stuck repeating one message now starts again on its own, and repeated messages no longer fill the session log.

Log out and back in once after updating.

## 0.5.9 (2026-11-05)

### Fixed

- With more than one screen, the Dock and menu bar no longer disappear or slide aside while desktops switch, when the main screen isn't the one at the top left.

Log out and back in once after updating.

## 0.5.8 (2026-11-04)

### Added

- Windows can be reflected in the glass of Sea Lion's Dock, as on Mavericks: Settings, Dock & Menu Bar, Reflect windows in the Dock's glass. It's off at first.
- Blur behind the menu bar and behind the Dock each have their own checkbox in Dock & Menu Bar, off at first.

### Changed

- The Desktop pane's checkbox is now just Translucent menu bar, as on Mavericks, and stays off at first: the menu bar then shows Sea Lion's picture of it as it is.
- Sea Lion's Dock glass is frostier, as on Mavericks, so less shows through it, and the reflections of its icons are softer.
- The Desktop pane shows three rows of desktop pictures, and Settings is never taller than the screen.
- Letting go of a dragged menu outside it, away from the menu bar, closes it, as on OS X.

### Fixed

- The gaps beside a window's title, and the one under its title bar, move the window instead of letting clicks through to the window behind.
- Icons in the Dock no longer show as a theme's small, plain symbol at some sizes.
- The shadows and reflections of Dock icons are no longer stretched while the Dock is resized.

Log out and back in once after updating.

## 0.5.7 (2026-11-01)

### Added

- Sea Lion's F3, F4 and F11 go to games: an X11 program such as Minecraft, or any full screen window, gets them instead of the desktop. Ctrl+Up still opens all windows there.
- The Mission Control and Launchpad keys of an Apple keyboard open all windows and the app grid in Sea Lion; Settings can record them.
- Files can be dropped onto a folder on the desktop to move them into it.
- Applications can have a name of your own, for example Bandstand can be called iTunes: Settings, App Icons & Names. The dock, menu bar, app grid, program switcher, window overview and search all show it, and the search still finds the application by its own name.

### Changed

- Screenshots are also copied to the clipboard, so you can paste them right away. They're still saved to the desktop.
- Apps and extensions without an icon of their own show a plain one in the App Store, instead of being left out.

### Fixed

- Files dropped on the desktop no longer replace a file of the same name there; they get a number, like "letter 2.txt".
- In App Icons & Names, the button that brings back an application's own icon is drawn as a button again under Sea Lion. It's now called Use Original.

Log out and back in once after updating.

## 0.5.6 (2026-11-01)

### Added

- Extensions from the App Store work right away, without logging out, and a new one is switched on when it's installed.
- The App Store lists apps and extensions separately.
- The menu bar and Dock can be translucent with a blur: Settings, Desktop, Translucent menu bar and Dock. It's off by default.
- Extensions can open their own panel from the menu bar and use the theme's colours (docs/extensions.md).

### Changed

- The title bar buttons stay lit while the pointer is between them.

### Fixed

- The menu bar and dock come back after waking from sleep or replugging a screen.
- A window's title bar no longer ends up under the menu bar, also after sleep.
- Files dragged from Dolphin can be dropped on the Theme Installer, the dock and the desktop.
- A newly minimized window sits next to the trash, where its genie lands.
- A window can be dragged from the gaps between its title bar buttons again.
- Dock & Menu Bar settings follow changes made from the dock.
- In Sea Lion, the desktop no longer shows through a line under the menu bar.

Log out and back in once after updating.

## 0.5.5 (2026-11-01)

- The App Store also offers extensions, starting with AirPods (the charge of your AirPods, noise control and Conversation Awareness in the menu bar). After getting one, log out and back in once, then switch it on in Settings.

## 0.5.4 (2026-10-30)

- An app can have its title bar run on into its toolbar, as the App Store's does, by adding `X-Mavernix-JoinedToolBar=true` to its desktop entry.

## 0.5.3 (2026-10-30)

- Dock & Menu Bar has a Show seconds box for the clock.
- Right-click the dock's divider to add Applications, Home, Desktop, Documents, Downloads, Pictures or Music to the dock.
- The app grid (Launchpad in Sea Lion) is in the app grid and search like a program. Drag it onto the dock to put its tile back after taking it out. Log out and back in once after updating.
- Taking a second screenshot during the first one's flash no longer flickers.

## 0.5.2 (2026-10-30)

- An icon dragged along the dock lands where you let it go, also when the dock lists programs that aren't installed. Holding a press until the menu opens, then sliding along the dock, still moves the icon.
- A panel clock that shows seconds ticks every second.
- Disk images (.dmg) open in the Theme Installer from search and dock folders too, instead of in the web browser. Log out and back in once after updating.
- The app grid opened by a key or gesture fades in with its icons and backdrop in place.
- A dock folder's waiting window no longer sits over fullscreen videos and games, and a folder such as Downloads is no longer read again in the background after you've looked at it.

## 0.5.1 (2026-10-30)

- The dock's magnification no longer stutters when the pointer passes over Launchpad or a folder.
- In Sea Lion, Notification Center no longer shows black at the screen's edge while the desktop slides aside. Log out and back in once after updating for all of the fix.
- The Theme Installer's list of new features keeps wrapped lines beside their bullet.

## 0.5.0 (2026-10-30)

- Menus work like a Mac's. Press a menu title, drag to an item and let go to choose it. Submenus stay open while you head for them, and menus fade out as they close.
- Hold a press on a dock icon to open its menu, then drag to an item and let go.
- A program's dock icon bounces when one of its windows needs your attention.
- In Sea Lion, Notification Center slides the desktop aside as on OS X 10.9. Click the desktop to bring it back.
- In Sea Lion, windows open with a little pop, and the app grid's icons settle into place like Launchpad's.
- System Preferences grows and shrinks to fit each pane, and its View menu lists every pane.
- Search and the app grid also find programs by what they do, so "term" finds your terminal.
- Sea Lion has Mavericks' icon for every program and System Preferences pane, and gives icons to many more Linux programs.
- Bandstand looks like iTunes 11 in Sea Lion, and the App Store's tabs get Mavericks' icons.
- The app grid, dock folders and System Preferences open faster, and the shell uses less memory.

## 0.4.0 (2026-10-30)

- New App Store. It offers apps made for Mavernix, starting with Bandstand, a music player. GET, then INSTALL, and the app is in your app grid; when a new version comes out, it's under Updates. Apps are installed for you alone, so no password is needed. In Sea Lion it looks like OS X 10.9's App Store, with its toolbar joined to the title bar, Mavericks' own back and forward buttons and search field, and it sits in the Dock next to System Preferences.

## 0.3.0 (2026-10-29)

- The dock has an Applications folder with all your programs. It works like any folder in the dock, and its Utilities folder opens right inside it, as on OS X.
- Right-click a program in the dock for its own options, such as New Window.
- Folders in the dock look and behave like OS X 10.9's: the grid's size, its scrolling, the arrow keys, and full names when you point at a long one.
- Long menus scroll, with arrows at the top and bottom.
- When an update brings Sea Lion something that needs a new import, the Theme Installer asks once. Smaller improvements arrive on their own.

## 0.2.1 (2026-10-29)

- Discord closed to the tray while maximized comes back when you open it again from the tray or the Dock. Before, its window could fail to appear until Discord was quit.
- Programs that draw their own title bar no longer get Mavernix's title bar for a moment as they open.
- The logo's top face is now the Leopard Aurora sky.

## 0.2.0 (2026-10-29)

- New Network pane in Settings. It lists every Wi-Fi network around you and the ones you've saved, with plain Connect, Disconnect and Forget buttons.
- The Wi-Fi menu in the menu bar now lists the networks around you, so you can join one, type its password or disconnect without opening Settings or installing anything else.
- New Mouse pane in Settings for tracking speed, scrolling speed, acceleration, scroll direction and which button is the main one.
- The Touchpad pane can now set tracking speed, acceleration and how a right-click works.
- Bluetooth keyboards, phones and other devices that ask for a PIN or a code can now be paired. Clicking a device in the Bluetooth menu connects or disconnects it.
- Clicking the desktop now makes the open window inactive, and the menu bar shows the desktop's own menus.
- Settings has a brightness slider for laptop screens, and volume sliders for your speakers and microphone.
- With more than one screen, Settings, Display shows a picture of them as they stand. Click one to change its resolution and size of text, drag them to arrange them, and drag the menu bar onto another screen to move the menu bar and dock there. Your arrangement is no longer lost when you change other settings.
- You can choose which icons show in the menu bar, switch the clock to 24 hours, and hide the files on the desktop.
- Lock Screen is now in the menu bar's session menu, and in Sea Lion's Apple menu.
- You get a warning when the battery runs low, and the battery menu has a shortcut to the Energy settings.
- Notifications can be cleared all at once with Clear All, or one at a time.
- Right-clicking an app in the app grid lets you open it or keep it in the dock. Keep in Dock and Remove from Dock are now right in the dock's menu instead of under Options.
- Programs without a launcher of their own now show up in the dock while they run.
- When you drag a file over the dock, the icons make room where it will land.
- App icons that fill their whole square are shrunk a little in the dock, so they match the theme's own icons.
- Dialogs now show a greyed-out minimise button instead of none.
- In the window overview you can close a window from its picture, and add or remove desktops with any theme.
- Searching in Settings now finds panes by everyday words, like "wifi", "wallpaper" or "brightness".
- Window buttons and the double-click on a title bar are now set in Settings, Windows, and the side setting moves the buttons of every window.
- Sea Lion switches spaces with Ctrl+Alt+arrows, so Ctrl+arrows keep moving by words in text fields.
- An imported look's desktops (Sea Lion's, say) now take in an update's changes by themselves at the next login, without importing the look again. A desktop file you changed by hand is kept beside the new one, as NAME.toml.before-update.
- Settings panes no longer get cut off or leave large empty areas, and the wording is plainer throughout.

## 0.1.5 (2026-10-27)

- New Startup pane in Settings (called Login Items in Sea Lion). It shows the programs that open when you log in. You can switch any of them off, add your own, or remove ones you added.
- Your computer can now go to sleep on its own after a while without use. Set it in Settings, Energy. It's off by default, and a playing video or a call keeps the computer awake.
- You can pick each screen's resolution and refresh rate in Settings, Display. If the screen goes dark, it switches back after 15 seconds unless you click Keep.
- Laptop screens usually offer just one size. Settings now also offers smaller sizes of the same shape, which look bigger and help with games. If you use Sea Lion, import the theme again to get the new labels.
- You can choose what closing the lid does in Settings, Energy: sleep, lock the screen, or nothing. When the laptop is plugged into a dock or another screen, closing the lid leaves it alone, as before.
- KDE apps like Konsole now follow the desktop's colours. Before, they could show dark text on white under a dark theme.
- Moving an Energy slider with the arrow keys could freeze the desktop. Fixed.

## 0.1.4 (2026-10-25)

- Sea Lion Dark's About This PC shows "OS X" under the logo in light grey; it was the light theme's dark grey, nearly lost on the dark window. Import the theme again to get the new picture.
- The battery menu's Show Percentage is kept between sessions, in the user's choices, instead of going back to the config's setting at the next login.

## 0.1.3 (2026-10-25)

- The desktop's name in the menu bar ("Desktop") can be changed in Settings, Desktop, for example to "Finder"; it changes at once, and the desktop's first menu stays under it.
- Sea Lion Dark's tool bar buttons (Settings' back, forward and Show All) have a bezel like the light theme's, from ProKit's dark segmented button, instead of Kvantum's flat stock look.
- A window whose program fixes its size, such as Settings, can no longer be resized by its edges or maximized: no resize pointer at its edges, and its maximize button is disabled. Themes may draw a disabled button (`disabled`); Sea Lion's are Apple's own.

## 0.1.2 (2026-10-25)

- Mouse pointers as part of a theme (`[cursors]`), for the compositor, GTK and other programs; Sea Lion's are made from the installer's own (the arrow, text beam and spinning wait cursor from CoreGraphics, the rest from HIServices' drawings).
- An About This Computer window (`mavernix-about`), in plain's Desktop menu and as "About This PC" in Sea Lion's logo menu: Sea Lion's is laid out as the original's, with its picture and small buttons, plain's is the system's name in large type; the processor, memory, startup disk, graphics and model, from files any user may read.
- The Theme Installer accepts installers of other OS X 10.9 versions: only the artwork files it reads by position must be 10.9.5's, not the CoreUI library, whose colours are found by name.
- Switching desktop while the session runs (the Theme Installer's Use button, Settings' Theme pane) wrote the new desktop but left the old panel and dock running until the next login: the shell inherited Wayfire's ignored SIGHUP.
- Qt programs got Kvantum's own dark look instead of the theme's: Kvantum does not look for themes through `XDG_DATA_DIRS`, so the session links its theme into `~/.config/Kvantum/`.
- Programs started on demand by D-Bus or systemd, such as Thunar's daemon, got no theme or icons: the session now hands them the look's environment and `XDG_DATA_DIRS`, updates it on a switch, and takes it back after the session.
- The Theme Installer no longer freezes while it checks the computer, reads a dropped installer or switches desktop: each runs beside the window, with a busy bar, and reading an installer can be stopped. Use waits for the switch and says why it failed.
- The Theme Installer reads the 5.3 GB installer image twice instead of eight times (its list of files is kept, and the parts come out in one pass); it needs 5 GB free while it runs instead of 4.5. One dated log holds the whole import, the sandboxed part included.

## 0.1.1 (2026-10-25)

- The package brings what a fresh system lacks: the plain theme's icons and font, and the Theme Installer's tools; a missing icon theme falls back to an installed one.
- foot is optional: the package no longer installs a terminal of its own.
- The keyboard layout test passes in every locale, not only in C, so `makepkg` no longer stops at it.
- Plainer wording in the Theme Installer and the docs.

## 0.1.0


The first public release.

- A desktop session on Wayfire and Quickshell: panel with the program's menus and status items, dock with magnification and folders, desktop icons, menus, notifications and their list, program switcher, app grid, window overview, search, lock screen, several desktops.
- Compositor plugins: window frames drawn from the theme, minimise effects, window pictures for the dock, touchpad gestures, tiling keys, shared edges between tiled windows.
- A settings window.
- The `plain` theme, and a theme format documented in `docs/themes/`; a theme can build on another (`based_on`), and `mavernix-check-theme` holds a theme to the format.
- Toolkit themes for Qt (through Kvantum) and GTK made from the desktop theme.
- File actions on the desktop through GLib's `gio`; folders open in the system's own file manager.
- The desktop's own menus in the panel while no window is active (`[desktop_menus]`): new folder, the usual folders, the app grid, emptying the wastebasket.
- The Theme Installer: makes a look's themes and desktops from an installer the user owns, each look a folder of data (`backend/looks/`), so far Sea Lion; a dropped file is recognised at once, and the first page shows which looks are installed (checked file by file: the artwork files it decodes must be 10.9.5's, other pictures and sounds may differ), with a window that shows each step; its launcher is put on the desktop at the first login.
- Program launchers on the desktop: an executable `.desktop` file starts its program and takes files dropped on it.
