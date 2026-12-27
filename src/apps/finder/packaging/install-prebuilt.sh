#!/bin/sh
set -e
cd "$(dirname "$0")"

SERVICE_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/dbus-1/services"
AUTOSTART_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/autostart"
BIN=/usr/bin/mavernix-finder

if [ "$(id -u)" = "0" ]; then
    echo "Run this as yourself, not with sudo: sh install.sh (it asks for your password when it needs it)."
    exit 1
fi

if [ "$1" = "--restore-dialogs" ]; then
    mavernix-use-finder-panels --undo
    exit 0
fi
if [ "$1" = "--restore-nautilus" ]; then
    rm -f "$SERVICE_DIR/org.freedesktop.FileManager1.service" "$AUTOSTART_DIR/mavernix-finder-service.desktop"
    pkill -f "mavernix-finder --dbus" 2>/dev/null || true
    xdg-mime default org.gnome.Nautilus.desktop inode/directory
    echo "Nautilus is the file manager again."
    exit 0
fi

echo "==> Installing what Finder needs (Qt 6, icons, archivers, disk images)"
if command -v apt-get >/dev/null 2>&1; then
    sudo apt-get install -y libqt6widgets6 libqt6dbus6 libqt6svg6 qt6-image-formats-plugins libwayland-client0 \
        desktop-file-utils xdg-utils udisks2 zip unzip ||
        sudo apt-get install -y libqt6widgets6t64 libqt6dbus6t64 libqt6svg6 qt6-image-formats-plugins libwayland-client0 \
            desktop-file-utils xdg-utils udisks2 zip unzip || true
    sudo apt-get install -y p7zip-full libarchive-tools 2>/dev/null || true
    sudo apt-get install -y gvfs gvfs-backends gvfs-fuse 2>/dev/null || true
    sudo apt-get install -y libqt6multimedia6 gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-libav 2>/dev/null ||
        sudo apt-get install -y libqt6multimedia6 2>/dev/null || true
    sudo apt-get install -y unrar 2>/dev/null || true
elif command -v dnf >/dev/null 2>&1; then
    sudo dnf install -y qt6-qtbase-gui qt6-qtsvg qt6-qtimageformats qt6-qtmultimedia udisks2 zip unzip p7zip bsdtar gvfs-mtp gvfs-gphoto2 gvfs-afc gvfs-fuse || true
elif command -v pacman >/dev/null 2>&1; then
    sudo pacman -S --needed --noconfirm qt6-base qt6-svg qt6-imageformats qt6-multimedia qt6-multimedia-ffmpeg udisks2 zip unzip 7zip libarchive gvfs gvfs-mtp gvfs-gphoto2 gvfs-afc || true
fi

if ldd usr/bin/mavernix-finder 2>&1 | grep -q "not found"; then
    echo "This build can't run here; missing:"
    ldd usr/bin/mavernix-finder | grep "not found"
    exit 1
fi
if ! QT_QPA_PLATFORM=offscreen ./usr/bin/mavernix-finder --version >/dev/null 2>&1; then
    echo "This build needs a newer Qt 6 than this system has (it was built against Qt 6.4)."
    echo "Build from source instead: in the repository, run  sh mavernix-finder/install.sh"
    exit 1
fi

echo "==> Copying Finder into /usr"
for f in usr/bin/*; do
    sudo install -m 755 "$f" "/usr/bin/$(basename "$f")"
done
( cd usr/share && find . -type f ) | while read -r f; do
    sudo install -D -m 644 "usr/share/$f" "/usr/share/$f"
done
sudo rm -f /usr/local/bin/mavernix-finder /usr/local/share/applications/mavernix-finder.desktop
if command -v update-desktop-database >/dev/null 2>&1; then
    sudo update-desktop-database /usr/share/applications || true
fi

echo "==> Making Finder your file manager"
if command -v xdg-mime >/dev/null 2>&1; then
    xdg-mime default mavernix-finder.desktop inode/directory || true
    xdg-mime default mavernix-finder.desktop application/x-gnome-saved-search || true
    xdg-mime default mavernix-finder.desktop x-scheme-handler/trash || true
fi
if command -v gio >/dev/null 2>&1; then
    gio mime inode/directory mavernix-finder.desktop >/dev/null 2>&1 || true
fi
mkdir -p "$SERVICE_DIR" "$AUTOSTART_DIR"
sed "s|@BIN@|$BIN|" data/org.freedesktop.FileManager1.service.in > "$SERVICE_DIR/org.freedesktop.FileManager1.service"
sed "s|@BIN@|$BIN|" data/mavernix-finder-service.desktop.in > "$AUTOSTART_DIR/mavernix-finder-service.desktop"
mavernix-use-finder-panels >/dev/null 2>&1 || true

if [ -f /usr/share/mavernix/shell/DockTile.qml ] && [ -d shell-patch ]; then
    PATCHES=/usr/share/mavernix-finder/shell-patch
    for f in shell-patch/*.py shell-patch/reapply-after-update.sh; do
        sudo install -D -m 755 "$f" "$PATCHES/$(basename "$f")"
    done

    echo "==> Keeping Finder's light on in the dock"
    sudo env MAVERNIX_NO_RESTART=1 python3 shell-patch/dock-finder-dot.py || echo "(the dock was left as it was)"

    if [ "$1" != "--theme-app-grid" ]; then
        echo "==> App Grid at Launchpad's size"
        sudo env MAVERNIX_NO_RESTART=1 python3 shell-patch/app-grid-size.py || echo "(the App Grid was left as it was)"
    fi

    echo "==> Keeping these after Mavernix updates"
    if [ -d /etc/apt/apt.conf.d ]; then
        echo "DPkg::Post-Invoke { \"[ -x $PATCHES/reapply-after-update.sh ] && $PATCHES/reapply-after-update.sh || true\"; };" |
            sudo tee /etc/apt/apt.conf.d/99mavernix-finder >/dev/null
    fi
    if [ -d /etc/pacman.d ]; then
        sudo mkdir -p /etc/pacman.d/hooks
        printf '%s\n' '[Trigger]' 'Operation = Install' 'Operation = Upgrade' 'Type = Path' \
            'Target = usr/share/mavernix/shell/*' '' '[Action]' \
            "Description = Putting back Finder's changes to the Mavernix shell..." \
            'When = PostTransaction' "Exec = $PATCHES/reapply-after-update.sh" |
            sudo tee /etc/pacman.d/hooks/mavernix-finder.hook >/dev/null
    fi
    if [ -d /etc/dnf/libdnf5-plugins/actions.d ]; then
        echo "post_transaction::::$PATCHES/reapply-after-update.sh" |
            sudo tee /etc/dnf/libdnf5-plugins/actions.d/mavernix-finder.actions >/dev/null
    fi
    SHELL_CHANGED=1
fi

echo "==> Restarting Finder"
pkill -x mavernix-finder 2>/dev/null || true
sleep 1
nohup "$BIN" --dbus >/dev/null 2>&1 &

echo
echo "Installed: $("$BIN" --version 2>/dev/null || echo Finder)."
echo "Press Ctrl+Alt+N in a Finder window to check: the New Smart Folder window should open."
if [ -n "$SHELL_CHANGED" ] && command -v mavernix-restart-shell >/dev/null 2>&1; then
    echo "==> Restarting the shell (dock, menu bar, App Grid)"
    mavernix-restart-shell --shell || true
fi
echo "If the menu bar still shows the old menus, run: mavernix-restart-shell"
