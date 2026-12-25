#!/usr/bin/env bash
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PW_CONFD="${XDG_CONFIG_HOME:-$HOME/.config}/pipewire/pipewire.conf.d"
BIN_DIR="$HOME/.local/bin"
APP_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
ICON_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/scalable/apps"
AUTOSTART_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/autostart"

echo "==> Installing X1C13 SmartAudio"

# Check required LV2 plugins & PipeWire tools
missing=()
for cmd in pw-cli pw-dump spa-json-dump python3; do
    command -v "$cmd" >/dev/null 2>&1 || missing+=("$cmd")
done
if [ ${#missing[@]} -gt 0 ]; then
    echo "Error: missing required tools: ${missing[*]}" >&2
    exit 1
fi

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

# Auto-detect internal speaker PipeWire sink (fallback to ThinkPad X1 Carbon Gen 13 default)
SPEAKER_SINK="${X1AUDIO_TARGET_SINK:-}"
if [ -z "$SPEAKER_SINK" ]; then
    SPEAKER_SINK="$(pw-dump | python3 -c '
import json, sys
for o in json.load(sys.stdin):
    p = o.get("info", {}).get("props", {})
    name = str(p.get("node.name", ""))
    if p.get("media.class") == "Audio/Sink" and "alsa_output." in name and "Speaker" in name:
        print(name)
        break
' 2>/dev/null || true)"
fi
if [ -z "$SPEAKER_SINK" ]; then
    SPEAKER_SINK="alsa_output.pci-0000_00_1f.3-platform-sof_sdw.HiFi__Speaker__sink"
    echo "Warning: could not auto-detect speaker sink; using default: $SPEAKER_SINK"
else
    echo "Detected speaker sink: $SPEAKER_SINK"
fi

mkdir -p "$PW_CONFD" "$BIN_DIR" "$APP_DIR" "$ICON_DIR" "$AUTOSTART_DIR"

# Install PipeWire filter-chain config with detected sink
sed "s|alsa_output\.pci-0000_00_1f\.3-platform-sof_sdw\.HiFi__Speaker__sink|$SPEAKER_SINK|g" \
    "$REPO_DIR/config/X1C13_Audio.conf" > "$PW_CONFD/X1C13_Audio.conf"
spa-json-dump "$PW_CONFD/X1C13_Audio.conf" >/dev/null

# Install CLI/TUI controller, KDE tray app, and icon
install -m 755 "$REPO_DIR/bin/x1audio" "$BIN_DIR/x1audio"
install -m 755 "$REPO_DIR/bin/x1audio-tray" "$BIN_DIR/x1audio-tray"
install -m 644 "$REPO_DIR/assets/x1audio.svg" "$ICON_DIR/x1audio.svg"

# Install desktop menu & KDE autostart entries (expanded with user's $HOME)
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

# Preserve current speaker volume across PipeWire restart
SAVED_VOL="$(wpctl status 2>/dev/null | awk '/Sinks:/,/Sources:/' | grep -i 'Speaker' | grep -oE 'vol: [0-9.]+' | head -n1 | awk '{print $2}' || true)"

echo "==> Restarting PipeWire..."
systemctl --user restart pipewire pipewire-pulse
sleep 2

if [ -n "$SAVED_VOL" ]; then
    SPK_ID="$(wpctl status 2>/dev/null | awk '/Sinks:/,/Sources:/' | grep -i 'Speaker' | grep -oE '[0-9]+' | head -n1 || true)"
    [ -n "$SPK_ID" ] && wpctl set-volume "$SPK_ID" "$SAVED_VOL" 2>/dev/null || true
fi

if python3 -c "import PyQt6" 2>/dev/null; then
    echo "==> Launching KDE tray app..."
    systemctl --user stop x1audio-tray 2>/dev/null || true
    systemd-run --user --unit=x1audio-tray --collect "$BIN_DIR/x1audio-tray" >/dev/null 2>&1 || true
else
    echo "Note: PyQt6 not installed — skipping GUI tray. CLI/TUI 'x1audio' is ready."
    echo "  Arch Linux: sudo pacman -S python-pyqt6"
fi

echo "==> Done! Run 'x1audio' in terminal or click the X1C13 SmartAudio icon in your KDE tray."
