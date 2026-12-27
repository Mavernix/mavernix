#!/bin/sh
set -e
cd "$(dirname "$0")"

SERVICE_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/dbus-1/services"
AUTOSTART_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/autostart"

if [ "$1" = "--restore-dialogs" ]; then
    python3 data/use-finder-panels.py --undo
    exit 0
fi

if [ "$1" = "--restore-nautilus" ]; then
    rm -f "$SERVICE_DIR/org.freedesktop.FileManager1.service" "$AUTOSTART_DIR/mavernix-finder-service.desktop"
    pkill -f "mavernix-finder --dbus" 2>/dev/null || true
    xdg-mime default org.gnome.Nautilus.desktop inode/directory
    echo "Nautilus is the file manager again."
    exit 0
fi

if command -v apt-get >/dev/null 2>&1; then
    sudo apt-get install -y build-essential cmake qt6-base-dev qt6-base-private-dev libwayland-dev libwayland-bin pkg-config qt6-multimedia-dev gstreamer1.0-plugins-good gstreamer1.0-libav libqt6svg6 qt6-image-formats-plugins ||
        sudo apt-get install -y build-essential cmake qtbase5-dev libqt5svg5
    sudo apt-get install -y zip unzip p7zip-full libarchive-tools desktop-file-utils || true
    sudo apt-get install -y gvfs gvfs-backends gvfs-fuse || true
    sudo apt-get install -y unrar 2>/dev/null || true
elif command -v dnf >/dev/null 2>&1; then
    sudo dnf install -y gcc-c++ cmake qt6-qtbase-devel qt6-qtsvg qt6-qtimageformats
    sudo dnf install -y zip unzip p7zip p7zip-plugins bsdtar || true
elif command -v pacman >/dev/null 2>&1; then
    sudo pacman -S --needed --noconfirm base-devel cmake qt6-base qt6-svg qt6-imageformats
    sudo pacman -S --needed --noconfirm zip unzip 7zip libarchive || true
fi
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j"$(nproc)"
sudo rm -f /usr/local/bin/mavernix-finder /usr/local/share/applications/mavernix-finder.desktop
sudo cmake --install build
if command -v update-desktop-database >/dev/null 2>&1; then
    sudo update-desktop-database /usr/share/applications || true
fi

BIN=/usr/bin/mavernix-finder

xdg-mime default mavernix-finder.desktop inode/directory
xdg-mime default mavernix-finder.desktop application/x-gnome-saved-search
xdg-mime default mavernix-finder.desktop x-scheme-handler/trash
if command -v gio >/dev/null 2>&1; then
    gio mime inode/directory mavernix-finder.desktop >/dev/null || true
fi

mkdir -p "$SERVICE_DIR" "$AUTOSTART_DIR"
sed "s|@BIN@|$BIN|" data/org.freedesktop.FileManager1.service.in > "$SERVICE_DIR/org.freedesktop.FileManager1.service"
sed "s|@BIN@|$BIN|" data/mavernix-finder-service.desktop.in > "$AUTOSTART_DIR/mavernix-finder-service.desktop"
SHELL_CHANGED=""
if [ -f /usr/share/mavernix/shell/DockTile.qml ]; then
    PATCHES=/usr/share/mavernix-finder/shell-patch
    for f in shell-patch/dock-finder-dot.py shell-patch/app-grid-size.py shell-patch/reapply-after-update.sh; do
        sudo install -D -m 755 "$f" "$PATCHES/$(basename "$f")"
    done
    echo "==> Keeping Finder's light on in the Dock"
    sudo env MAVERNIX_NO_RESTART=1 python3 "$PATCHES/dock-finder-dot.py" || echo "(the Dock was left as it was)"
    sudo env MAVERNIX_NO_RESTART=1 python3 "$PATCHES/app-grid-size.py" >/dev/null 2>&1 || true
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

pkill -x mavernix-finder 2>/dev/null || true
pkill -f "mavernix-finder --dbus" 2>/dev/null || true
sleep 0.5
nohup "$BIN" --dbus >/dev/null 2>&1 &

python3 data/use-finder-panels.py || true
if [ -n "$SHELL_CHANGED" ]; then
    if command -v mavernix-restart-shell >/dev/null 2>&1; then
        mavernix-restart-shell --shell >/dev/null 2>&1 || true
    else
        pkill -x qs 2>/dev/null || true
    fi
fi

echo "Installed. Finder is now your file manager (log out and back in if Nautilus is still open)."
