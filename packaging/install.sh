#!/usr/bin/env bash
set -euo pipefail

if [[ "$(id -u)" -eq 0 ]]; then
    echo "Error: do not run install.sh as root. Run it as your normal user; sudo is invoked only for system files." >&2
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
BIN_SRC="${1:-${REPO_ROOT}/build/halo}"
AMBIENT_SRC="$(dirname "${BIN_SRC}")/halo-ambient"
RULE_SRC="${SCRIPT_DIR}/70-halo.rules"
UNIT_SRC="${SCRIPT_DIR}/halo.service"
DESKTOP_SRC="${SCRIPT_DIR}/io.github.halo.desktop"
ICONS_SRC="${SCRIPT_DIR}/icons"

if [[ ! -x "${BIN_SRC}" ]]; then
    echo "Error: binary not found or not executable: ${BIN_SRC}" >&2
    echo "Build it first with: cmake -B build -G Ninja && cmake --build build" >&2
    exit 1
fi

DATA_HOME="${XDG_DATA_HOME:-${HOME}/.local/share}"
CONFIG_HOME="${XDG_CONFIG_HOME:-${HOME}/.config}"
SYSTEMD_USER_DIR="${CONFIG_HOME}/systemd/user"
DESKTOP_DIR="${DATA_HOME}/applications"
HICOLOR_DIR="${DATA_HOME}/icons/hicolor"

# Migrate from the previous loq-rgb name if present.
if systemctl --user list-unit-files loq-rgb.service >/dev/null 2>&1; then
    echo "Stopping and disabling legacy loq-rgb.service..."
    systemctl --user disable --now loq-rgb.service 2>/dev/null || true
    rm -f "${SYSTEMD_USER_DIR}/loq-rgb.service"
fi
rm -f "${DESKTOP_DIR}/io.github.loqrgb.desktop" "${HICOLOR_DIR}/scalable/apps/io.github.loqrgb.svg" "${HICOLOR_DIR}/scalable/apps/io.github.halo.svg"

if [[ -d "${CONFIG_HOME}/loq-rgb" && ! -d "${CONFIG_HOME}/halo" ]]; then
    echo "Migrating user config from ${CONFIG_HOME}/loq-rgb to ${CONFIG_HOME}/halo..."
    mkdir -p "${CONFIG_HOME}/halo"
    cp -a "${CONFIG_HOME}/loq-rgb/." "${CONFIG_HOME}/halo/"
fi

for legacy_bin in /usr/local/bin/loq-rgb /usr/local/bin/loq-rgb-ambient /etc/udev/rules.d/70-loq-rgb.rules; do
    if [[ -f "${legacy_bin}" ]]; then
        echo "Removing legacy ${legacy_bin} (requires sudo)..."
        sudo rm -f "${legacy_bin}"
    fi
done

echo "Installing /usr/local/bin/halo (requires sudo)..."
sudo install -m 0755 "${BIN_SRC}" /usr/local/bin/halo

if [[ -x "${AMBIENT_SRC}" ]]; then
    echo "Installing /usr/local/bin/halo-ambient (requires sudo)..."
    sudo install -m 0755 "${AMBIENT_SRC}" /usr/local/bin/halo-ambient
fi

echo "Installing /etc/udev/rules.d/70-halo.rules (requires sudo)..."
sudo install -m 0644 "${RULE_SRC}" /etc/udev/rules.d/70-halo.rules

echo "Reloading udev rules and triggering 048d:c993 hidraw nodes (requires sudo)..."
sudo udevadm control --reload-rules
sudo udevadm trigger --action=add --subsystem-match=hidraw --property-match=ID_VENDOR_ID=048d --property-match=ID_MODEL_ID=c993
sudo udevadm settle

echo "Installing desktop entry and icon for current user..."
mkdir -p "${DESKTOP_DIR}"
install -m 0644 "${DESKTOP_SRC}" "${DESKTOP_DIR}/io.github.halo.desktop"
for sz in 32x32 48x48 64x64 128x128 256x256 512x512; do
    mkdir -p "${HICOLOR_DIR}/${sz}/apps"
    install -m 0644 "${ICONS_SRC}/${sz}/io.github.halo.png" "${HICOLOR_DIR}/${sz}/apps/io.github.halo.png"
done

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${DESKTOP_DIR}" 2>/dev/null || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t "${HICOLOR_DIR}" 2>/dev/null || true
fi
if command -v kbuildsycoca6 >/dev/null 2>&1; then
    kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
fi

echo "Installing user systemd unit to ${SYSTEMD_USER_DIR}/halo.service..."
mkdir -p "${SYSTEMD_USER_DIR}"
install -m 0644 "${UNIT_SRC}" "${SYSTEMD_USER_DIR}/halo.service"

echo "Enabling and starting halo.service..."
systemctl --user daemon-reload
systemctl --user enable --now halo.service
systemctl --user restart halo.service

echo "Done. Check status with: systemctl --user status halo.service"
