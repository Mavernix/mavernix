#!/bin/sh
set -e
cd "$(dirname "$0")"
BIN=/usr/bin/mavernix-messages

if [ "$(id -u)" = "0" ]; then
    echo "Run this as yourself, not with sudo: sh install.sh (it asks for your password when it needs it)."
    exit 1
fi

if [ "$1" = "--uninstall" ]; then
    pkill -x mavernix-messages 2>/dev/null || true
    sudo rm -f "$BIN" /usr/share/applications/mavernix-messages.desktop
    echo "Messages is removed. Your sign-in is still in ~/.config/Mavernix/Messages.conf; delete that file to forget it."
    exit 0
fi

echo "==> Installing what Messages needs (Qt 6, emoji font)"
if command -v apt-get >/dev/null 2>&1; then
    sudo apt-get install -y libqt6widgets6 libqt6network6 libqt6websockets6 libqt6dbus6 qt6-image-formats-plugins \
        fonts-noto-color-emoji desktop-file-utils ||
        sudo apt-get install -y libqt6widgets6t64 libqt6network6t64 libqt6websockets6 libqt6dbus6t64 qt6-image-formats-plugins \
            fonts-noto-color-emoji desktop-file-utils || true
elif command -v dnf >/dev/null 2>&1; then
    sudo dnf install -y qt6-qtbase-gui qt6-qtwebsockets qt6-qtimageformats google-noto-emoji-color-fonts || true
elif command -v pacman >/dev/null 2>&1; then
    sudo pacman -S --needed --noconfirm qt6-base qt6-websockets qt6-imageformats noto-fonts-emoji || true
fi

prebuilt_ok() {
    [ -x usr/bin/mavernix-messages ] || return 1
    ldd usr/bin/mavernix-messages 2>&1 | grep -q "not found" && return 1
    QT_QPA_PLATFORM=offscreen ./usr/bin/mavernix-messages --version >/dev/null 2>&1
}

if prebuilt_ok; then
    echo "==> Using the prebuilt Messages"
    NEW=usr/bin/mavernix-messages
else
    echo "==> The prebuilt program can't run here; building from source"
    if command -v apt-get >/dev/null 2>&1; then
        sudo apt-get install -y build-essential cmake qt6-base-dev qt6-websockets-dev
    elif command -v dnf >/dev/null 2>&1; then
        sudo dnf install -y gcc-c++ cmake qt6-qtbase-devel qt6-qtwebsockets-devel
    elif command -v pacman >/dev/null 2>&1; then
        sudo pacman -S --needed --noconfirm base-devel cmake qt6-base qt6-websockets
    fi
    cmake -S source -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
    cmake --build build -j"$(nproc)"
    NEW=build/mavernix-messages
fi

echo "==> Copying Messages into /usr"
sudo install -m 755 "$NEW" "$BIN"
sudo install -D -m 644 usr/share/applications/mavernix-messages.desktop /usr/share/applications/mavernix-messages.desktop
if command -v update-desktop-database >/dev/null 2>&1; then
    sudo update-desktop-database /usr/share/applications || true
fi
command -v fc-cache >/dev/null 2>&1 && fc-cache -f >/dev/null 2>&1 || true

echo
echo "Installed: $("$BIN" --version 2>/dev/null || echo Messages)."
echo "Open Messages from the app grid, or run: mavernix-messages"
echo "To look around without an account first: mavernix-messages --demo"
