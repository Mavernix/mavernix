#!/usr/bin/env python3
"""Makes Finder's Open and Save panels the ones apps show, for this account.

  python3 use-finder-panels.py          turn on
  python3 use-finder-panels.py --undo   back to the previous dialogs

1. xdg-desktop-portal: FileChooser goes to Finder (portals.conf), every other
   portal stays where it was.
2. Firefox-based browsers (Firefox, Zen, LibreWolf, Floorp, Waterfox): told to
   use the portal's file picker (user.js in each profile).
3. GTK and Electron apps: asked to use the portal (environment.d), from the
   next login.
"""
import glob
import os
import shutil
import subprocess
import sys

MARK = "mavernix-finder"
HOME = os.path.expanduser("~")
CONFIG = os.environ.get("XDG_CONFIG_HOME") or os.path.join(HOME, ".config")
USER_PORTAL_DIR = os.path.join(CONFIG, "xdg-desktop-portal")
BACKUP_SUFFIX = ".before-finder-panels"
FIREFOX_PREF = 'user_pref("widget.use-xdg-desktop-portal.file-picker", 1); // ' + MARK
ENV_FILE = os.path.join(CONFIG, "environment.d", "90-mavernix-finder-panels.conf")
PORTALS = "/usr/share/xdg-desktop-portal/portals"


def desktops():
    return [d.lower() for d in os.environ.get("XDG_CURRENT_DESKTOP", "").split(":") if d]


def portal_dirs():
    dirs = [USER_PORTAL_DIR]
    for d in (os.environ.get("XDG_CONFIG_DIRS") or "/etc/xdg").split(":"):
        if d:
            dirs.append(os.path.join(d, "xdg-desktop-portal"))
    dirs += ["/etc/xdg-desktop-portal", "/usr/share/xdg-desktop-portal"]
    return dirs


def effective_config():
    """The portals.conf xdg-desktop-portal reads now, as it looks for one."""
    for d in portal_dirs():
        for name in [f"{desk}-portals.conf" for desk in desktops()] + ["portals.conf"]:
            path = os.path.join(d, name)
            if os.path.isfile(path):
                return path
    return None


def installed_backends():
    return {os.path.basename(p)[:-7] for p in glob.glob(os.path.join(PORTALS, "*.portal"))}


def with_file_chooser(text):
    """`text` with org.freedesktop.impl.portal.FileChooser=mavernix under [preferred]."""
    out, in_preferred, done, saw_preferred = [], False, False, False
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith("["):
            if in_preferred and not done:
                out.append("org.freedesktop.impl.portal.FileChooser=mavernix")
                done = True
            in_preferred = stripped == "[preferred]"
            saw_preferred = saw_preferred or in_preferred
        elif in_preferred and stripped.split("=")[0].strip() == "org.freedesktop.impl.portal.FileChooser":
            continue
        out.append(line)
    if in_preferred and not done:
        out.append("org.freedesktop.impl.portal.FileChooser=mavernix")
    elif not saw_preferred:
        out += ["", "[preferred]", "org.freedesktop.impl.portal.FileChooser=mavernix"]
    return "\n".join(out) + "\n"


def setup_portal():
    os.makedirs(USER_PORTAL_DIR, exist_ok=True)
    current = effective_config()
    if current and os.path.dirname(current) == USER_PORTAL_DIR:
        target = current
        text = open(target).read()
        if not text.startswith(f"# {MARK}") and not os.path.exists(target + BACKUP_SUFFIX):
            shutil.copy2(target, target + BACKUP_SUFFIX)
    else:
        target = os.path.join(USER_PORTAL_DIR, "portals.conf")
        if current:
            text = f"# {MARK}: copied from {current}\n" + open(current).read()
        else:
            have = installed_backends()
            lines = [f"# {MARK}: written as there was no portals.conf", "[preferred]"]
            if "gtk" in have:
                lines.append("default=gtk")
            elif "gnome" in have:
                lines.append("default=gnome")
            if "wlr" in have:
                lines += ["org.freedesktop.impl.portal.ScreenCast=wlr", "org.freedesktop.impl.portal.Screenshot=wlr"]
            text = "\n".join(lines) + "\n"
    with open(target, "w") as f:
        f.write(with_file_chooser(text))
    print(f"Portal: file dialogs go to Finder ({target}).")


def undo_portal():
    for path in glob.glob(os.path.join(USER_PORTAL_DIR, "*portals.conf")):
        if os.path.exists(path + BACKUP_SUFFIX):
            shutil.move(path + BACKUP_SUFFIX, path)
        if open(path).read().startswith(f"# {MARK}"):
            os.remove(path)


def browser_profiles():
    roots = [
        "~/.mozilla/firefox", "~/.config/mozilla/firefox", "~/.zen", "~/.config/zen", "~/.librewolf",
        "~/.floorp", "~/.waterfox", "~/snap/firefox/common/.mozilla/firefox",
        "~/.var/app/*/.mozilla/firefox", "~/.var/app/*/.zen", "~/.var/app/*/.librewolf",
        "~/.var/app/*/.floorp", "~/.var/app/*/config/zen",
    ]
    found = set()
    for root in roots:
        for base in glob.glob(os.path.expanduser(root)):
            for prefs in glob.glob(os.path.join(base, "*", "prefs.js")) + glob.glob(os.path.join(base, "Profiles", "*", "prefs.js")):
                found.add(os.path.dirname(prefs))
    return sorted(found)


def setup_browsers():
    for profile in browser_profiles():
        user_js = os.path.join(profile, "user.js")
        text = open(user_js).read() if os.path.exists(user_js) else ""
        if FIREFOX_PREF in text:
            continue
        with open(user_js, "a") as f:
            if text and not text.endswith("\n"):
                f.write("\n")
            f.write(FIREFOX_PREF + "\n")
        print(f"Browser profile: {profile}")


def undo_browsers():
    for profile in browser_profiles():
        user_js = os.path.join(profile, "user.js")
        if not os.path.exists(user_js):
            continue
        lines = open(user_js).read().splitlines()
        kept = [l for l in lines if MARK not in l]
        if kept != lines:
            with open(user_js, "w") as f:
                f.write("\n".join(kept) + ("\n" if kept else ""))
            prefs = os.path.join(profile, "prefs.js")
            if os.path.exists(prefs):
                plines = open(prefs).read().splitlines()
                plines = [l for l in plines if "widget.use-xdg-desktop-portal.file-picker" not in l]
                with open(prefs, "w") as f:
                    f.write("\n".join(plines) + "\n")


def setup_env():
    os.makedirs(os.path.dirname(ENV_FILE), exist_ok=True)
    with open(ENV_FILE, "w") as f:
        f.write(f"# {MARK}: GTK 3, GTK 4 and Electron apps use the portal's file chooser\n"
                "GTK_USE_PORTAL=1\nGDK_DEBUG=portals\n")
    subprocess.run(["systemctl", "--user", "set-environment", "GTK_USE_PORTAL=1", "GDK_DEBUG=portals"],
                   stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
    subprocess.run(["dbus-update-activation-environment", "GTK_USE_PORTAL=1", "GDK_DEBUG=portals"],
                   stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)


def undo_env():
    if os.path.exists(ENV_FILE):
        os.remove(ENV_FILE)
    subprocess.run(["systemctl", "--user", "unset-environment", "GTK_USE_PORTAL", "GDK_DEBUG"],
                   stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)


def restart_portal():
    r = subprocess.run(["systemctl", "--user", "restart", "xdg-desktop-portal.service"],
                       stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
    if r.returncode != 0:
        subprocess.run(["pkill", "-x", "xdg-desktop-portal"], stderr=subprocess.DEVNULL)


def main():
    if "--undo" in sys.argv:
        undo_portal()
        undo_browsers()
        undo_env()
        restart_portal()
        print("Apps use their previous file dialogs again (restart open apps).")
        return
    if not os.path.exists(os.path.join(PORTALS, "mavernix.portal")):
        sys.exit("Finder's portal file is missing; install Finder first (sh install.sh).")
    setup_portal()
    setup_browsers()
    setup_env()
    restart_portal()
    print("Done. Restart your browser and other open apps to get Finder's panels.")


if __name__ == "__main__":
    main()
