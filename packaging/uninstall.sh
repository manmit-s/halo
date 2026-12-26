#!/usr/bin/env bash
set -euo pipefail

if [[ "$(id -u)" -eq 0 ]]; then
    echo "Error: do not run uninstall.sh as root. Run it as your normal user; sudo is invoked only for system files." >&2
    exit 1
fi

DATA_HOME="${XDG_DATA_HOME:-${HOME}/.local/share}"
SYSTEMD_USER_DIR="${XDG_CONFIG_HOME:-${HOME}/.config}/systemd/user"
UNIT_DEST="${SYSTEMD_USER_DIR}/halo.service"
DESKTOP_DEST="${DATA_HOME}/applications/io.github.halo.desktop"
HICOLOR_DIR="${DATA_HOME}/icons/hicolor"

echo "Stopping and disabling halo.service..."
systemctl --user disable --now halo.service 2>/dev/null || true

rm -f "${UNIT_DEST}" "${DESKTOP_DEST}" "${HICOLOR_DIR}/scalable/apps/io.github.halo.svg"
for sz in 32x32 48x48 64x64 128x128 256x256 512x512; do
    rm -f "${HICOLOR_DIR}/${sz}/apps/io.github.halo.png"
done
systemctl --user daemon-reload

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${DATA_HOME}/applications" 2>/dev/null || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t "${HICOLOR_DIR}" 2>/dev/null || true
fi

if [[ -f /etc/udev/rules.d/70-halo.rules ]]; then
    echo "Removing /etc/udev/rules.d/70-halo.rules (requires sudo)..."
    sudo rm -f /etc/udev/rules.d/70-halo.rules
    sudo udevadm control --reload-rules
    sudo udevadm trigger --action=add --subsystem-match=hidraw --property-match=ID_VENDOR_ID=048d --property-match=ID_MODEL_ID=c993
    sudo udevadm settle
fi

if [[ -f /usr/local/bin/halo ]]; then
    echo "Removing /usr/local/bin/halo (requires sudo)..."
    sudo rm -f /usr/local/bin/halo
fi

if [[ -f /usr/local/bin/halo-ambient ]]; then
    echo "Removing /usr/local/bin/halo-ambient (requires sudo)..."
    sudo rm -f /usr/local/bin/halo-ambient
fi

echo "Uninstall complete. User config in ${XDG_CONFIG_HOME:-${HOME}/.config}/halo/ was kept."
