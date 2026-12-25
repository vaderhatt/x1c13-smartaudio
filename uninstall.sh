#!/usr/bin/env bash
set -euo pipefail

PW_CONFD="${XDG_CONFIG_HOME:-$HOME/.config}/pipewire/pipewire.conf.d"
BIN_DIR="$HOME/.local/bin"
APP_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
ICON_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/scalable/apps"
AUTOSTART_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/autostart"

echo "==> Uninstalling X1C13 SmartAudio"

systemctl --user stop x1audio-tray 2>/dev/null || true

rm -f \
    "$PW_CONFD/X1C13_Audio.conf" \
    "$BIN_DIR/x1audio" \
    "$BIN_DIR/x1audio-tray" \
    "$APP_DIR/x1audio-tray.desktop" \
    "$AUTOSTART_DIR/x1audio-tray.desktop" \
    "$ICON_DIR/x1audio.svg"

update-desktop-database "$APP_DIR" 2>/dev/null || true

echo "==> Restarting PipeWire..."
systemctl --user restart pipewire pipewire-pulse

echo "==> Uninstalled cleanly."
