#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PW_CONFD="${XDG_CONFIG_HOME:-$HOME/.config}/pipewire/pipewire.conf.d"
BIN_DIR="$HOME/.local/bin"
APP_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
ICON_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/scalable/apps"
AUTOSTART_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/autostart"

echo "==> Building & Installing X1C13 SmartAudio (C++ / libpipewire)"

missing=()
for cmd in g++ pkg-config make spa-json-dump; do
    command -v "$cmd" >/dev/null 2>&1 || missing+=("$cmd")
done
if [ ${#missing[@]} -gt 0 ]; then
    echo "Error: missing build tools: ${missing[*]}" >&2
    exit 1
fi

for pc in libpipewire-0.3 ncursesw; do
    if ! pkg-config --exists "$pc"; then
        echo "Error: missing development headers for $pc" >&2
        exit 1
    fi
done

if command -v lv2info >/dev/null 2>&1; then
    for uri in \
        http://lsp-plug.in/plugins/lv2/para_equalizer_x16_lr \
        http://lsp-plug.in/plugins/lv2/mb_compressor_stereo \
        http://lsp-plug.in/plugins/lv2/limiter_stereo \
        http://calf.sourceforge.net/plugins/BassEnhancer \
        http://calf.sourceforge.net/plugins/Exciter \
        http://calf.sourceforge.net/plugins/StereoTools; do
        if ! lv2info "$uri" >/dev/null 2>&1; then
            echo "Error: missing LV2 plugin: $uri" >&2
            echo "  Arch Linux:    sudo pacman -S lsp-plugins-lv2 calf" >&2
            echo "  Debian/Ubuntu: sudo apt install lsp-plugins-lv2 calf-plugins" >&2
            echo "  Fedora:        sudo dnf install lsp-plugins-lv2 lv2-calf-plugins pipewire-module-filter-chain-lv2" >&2
            exit 1
        fi
    done
fi

BUILD_TRAY=0
if pkg-config --exists Qt6Widgets Qt6Network; then
    BUILD_TRAY=1
    make -C "$REPO_DIR" -j"$(nproc)" all
else
    echo "Note: Qt6 development headers not found — building CLI/TUI only."
    make -C "$REPO_DIR" -j"$(nproc)" cli
fi

mkdir -p "$PW_CONFD" "$BIN_DIR" "$APP_DIR" "$ICON_DIR" "$AUTOSTART_DIR"

# Install binaries & assets
systemctl --user stop x1audio-tray 2>/dev/null || true
install -m 755 "$REPO_DIR/build/x1audio" "$BIN_DIR/x1audio"
install -m 644 "$REPO_DIR/assets/x1audio.svg" "$ICON_DIR/x1audio.svg"

if [ "$BUILD_TRAY" -eq 1 ]; then
    install -m 755 "$REPO_DIR/build/x1audio-tray" "$BIN_DIR/x1audio-tray"
    cat > "$APP_DIR/x1audio-tray.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=X1C13 SmartAudio
GenericName=Speaker Audio DSP
Comment=SmartAmp + Dolby-style live audio tuning for ThinkPad X1 Carbon Gen 13
Exec=$BIN_DIR/x1audio-tray --show
Icon=x1audio
Terminal=false
Categories=AudioVideo;Audio;Mixer;Settings;
StartupNotify=false
EOF

    cat > "$AUTOSTART_DIR/x1audio-tray.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=X1C13 SmartAudio Tray
Comment=Start X1C13 SmartAudio in KDE System Tray
Exec=$BIN_DIR/x1audio-tray
Icon=x1audio
Terminal=false
X-KDE-autostart-after=panel
OnlyShowIn=KDE;
StartupNotify=false
EOF
    update-desktop-database "$APP_DIR" 2>/dev/null || true
fi

# Install PipeWire filter-chain config with auto-detected speaker sink
SAVED_VOL="$(wpctl status 2>/dev/null | awk '/Sinks:/,/Sources:/' | grep -i 'Speaker' | grep -oE 'vol: [0-9.]+' | head -n1 | awk '{print $2}' || true)"

"$REPO_DIR/build/x1audio" setup --no-restart
echo "==> Restarting PipeWire..."
systemctl --user restart pipewire pipewire-pulse
sleep 2

if [ -n "$SAVED_VOL" ]; then
    SPK_ID="$(wpctl status 2>/dev/null | awk '/Sinks:/,/Sources:/' | grep -i 'Speaker' | grep -oE '[0-9]+' | head -n1 || true)"
    [ -n "$SPK_ID" ] && wpctl set-volume "$SPK_ID" "$SAVED_VOL" 2>/dev/null || true
fi

if [ "$BUILD_TRAY" -eq 1 ]; then
    echo "==> Launching KDE tray app..."
    systemd-run --user --unit=x1audio-tray --collect "$BIN_DIR/x1audio-tray" >/dev/null 2>&1 || true
fi

echo "==> Done! Run 'x1audio' in terminal or click the X1C13 SmartAudio icon in your KDE tray."
