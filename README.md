<div align="center">

<img src="packaging/io.github.halo.png" width="144" alt="Halo icon" />

# **Halo**

### *4-zone RGB keyboard control & screen-reactive Ambient lighting for Lenovo LOQ laptops on Fedora KDE Plasma 6.*

**C++20 • Qt 6 / QML • Wayland-native • Single-writer daemon • PipeWire + ScreenCast Portal • Zero root runtime**

<br/>

![Platform](https://img.shields.io/badge/Platform-Fedora_45_•_KDE_Plasma_6-1d9bf0?style=flat-square&logo=fedora&logoColor=white)
![Display](https://img.shields.io/badge/Display-Wayland-34d399?style=flat-square)
![Hardware](https://img.shields.io/badge/Device-ITE_8295_(048d:c993)-8a60e8?style=flat-square)
![Stack](https://img.shields.io/badge/Stack-C++20_•_Qt_6.12_•_PipeWire-e8ebf2?style=flat-square&labelColor=161a23)
![Tests](https://img.shields.io/badge/Unit_Tests-4%2F4_Passing-34d399?style=flat-square)

<br/>

<img src="docs/halo-gui.png" width="960" alt="Halo GUI screenshot: 4-zone keyboard preview, lighting controls, Colour Lab, ambient bar, and profiles" />

<sub>Aurora glass UI — live 4-zone keyboard preview, lighting effects, Colour Lab, Ambient bar, and profiles. The UI accent follows the active zone colour.</sub>

</div>

---

## Why Halo exists

Most Linux laptop RGB scripts either blast raw HID packets straight from a GUI, fight over `/dev/hidraw*`, break across suspend/resume, require `chmod 0666` / running as root, or ignore Wayland completely.

**Halo** treats the keyboard like real systems software:

- **One owner of the device** — a tiny headless daemon (`halo --daemon`) is the *sole writer* to the ITE 8295 controller. The GUI never opens `/dev/hidraw*`.
- **Crash-isolated Ambient mode** — screen capture runs in a separate helper process (`halo-ambient`) over `xdg-desktop-portal` ScreenCast v6 + PipeWire. If capture dies, the daemon catches it immediately and restores your previous colours.
- **Survives reboot & sleep** — systemd user unit, atomic `QSaveFile` persistence, `org.freedesktop.login1.Manager.PrepareForSleep` listener, exponential backoff reconnect (`0.5 → 1 → 2 → 4 → 8 s`), plus a `+2 s` post-resume confirmation write in case firmware resets late.
- **Honest, polished UI** — dark "Aurora" layered glass inside a frameless Wayland-safe window (`startSystemMove` / `startSystemResize`) whose accent tints live from the active zone colour. A staggered 4-zone keyboard hero with numpad is drawn purely in QML with `MultiEffect` underglow, exact staggered zone perimeter outlines, WCAG-luminance-adjusted keycap legends, and live animated previews for Breath / Wave / Smooth that follow the hardware speed and direction.
- **Minimal privileges** — no `sudo` at runtime, no `0666` udev hacks, no `root` `system-sleep` scripts, no keystroke reading, no frames saved or sent anywhere.

---

## Curated default presets

All 4 built-in presets launch at **low brightness** (`brightness = 1`) and use harmonious 4-zone progressions (left → right) — no flat single-colour presets, no harsh neon slop.

| Preset | Zone 1 | Zone 2 | Zone 3 | Zone 4 | Mood |
|---|---|---|---|---|---|
| **Twilight** | `#4A5CE8` | `#8A60E8` | `#D46A92` | `#F28C5E` | Indigo → violet → dusty rose → warm peach |
| **Nordic Forest** | `#1E9E6E` | `#2FB89C` | `#3FA9CC` | `#5C8CE6` | Pine emerald → jade → fjord teal → alpine blue |
| **Ember & Gold** | `#B83244` | `#D95B38` | `#ED8E34` | `#F5C45E` | Garnet → burnt sienna → amber → lantern gold |
| **Matcha & Cream** | `#5B9A68` | `#88BA82` | `#D6C28F` | `#E09F70` | Sage moss → matcha → warm oat → muted peach |

---

## GUI tour

- **Aurora header** — gradient brand mark, semantic device-status pill (Connected / Permission denied / Not found / Daemon stopped), last-applied note, **Reapply**, prominent gradient **Power** button, settings menu (minimise-to-tray), and frameless window controls.
- **Live keyboard hero** — 4-zone backlit keyboard preview with staggered key rows, numpad, per-key colour spill, blurred underglow, and exact zone contours. Zone chips show each zone's hex colour; click a zone or cycle with ← / →. Breath pulses brightness, Smooth cycles the spectrum, and Wave sweeps continuously using the selected speed and Left → Right / Right → Left direction.
- **Lighting controls** — 2×2 effect tiles (Static, Breath, Wave, Smooth) with hand-drawn glyphs and short descriptions, Off / Low / High brightness, plus Speed (1–4) and Direction rows that appear only for effects that use them. Card heights are fixed so switching effects never shifts the layout.
- **Colour Lab** — HSV wheel in a sunken glass well + Value slider, strict `#RRGGBB` hex field, **Copy** button (copies the hex with a transient toast), curated preset chips that highlight when they match the current zones, and **Shuffle** which applies a freshly generated harmonious four-zone palette.
- **Ambient bar** — animated equaliser, live status pill (`Idle` / `Requesting` / `Capturing` / `Error` / `Stopped`), custom animated on/off switch, Smoothness and Intensity sliders with percentage readouts, and a contextual guidance/error strip.
- **Profiles bar** — inline profile chips with a count badge; save, load, rename, and delete with inline confirmation and validation.
- **Accessibility** — visible keyboard focus rings, `Accessible` roles/names on custom controls, keyboard zone cycling on the keyboard hero, and arrow-key hue/saturation nudging on the colour wheel.
- **Failure states** — disconnected, permission-denied, or error states show an actionable banner with a **Reconnect** action; all controls disable cleanly when the daemon is unavailable.

All controls reflect daemon state over D-Bus; the GUI never opens `/dev/hidraw*`.

---

## Architecture

```mermaid
flowchart LR
    GUI["Halo GUI & Tray\n(halo — QApplication)"] -->|"Session D-Bus\nio.github.halo"| Daemon["Headless Daemon\n(halo --daemon)"]
    CLI["CLI Tools\n(halo --apply / --off)"] -->|"D-Bus if running\n(else direct)"| Daemon
    Logind["systemd-logind\nPrepareForSleep(bool)"] -->|"System D-Bus"| Daemon
    Helper["Ambient Helper\n(halo-ambient)"] -->|"SetLiveColors /\nClearLiveColors"| Daemon
    Portal["xdg-desktop-portal\nScreenCast v6 + PipeWire"] -->|"MemFd / MemPtr\n≤ 20 FPS"| Helper
    Daemon -->|"33-byte HID\nFeature Report 0xCC"| HID["ITE 8295\n048d:c993\n0xFF89:0x00CC"]
    Daemon --> Disk["~/.config/halo/\nstate.json • profiles.json\nambient.json (0600)"]
```

| Process | Role | Opens `/dev/hidraw*`? |
|---|---|---|
| `halo --daemon` | Sole HID writer, D-Bus service (`io.github.halo`), state persistence, sleep/resume, helper supervision | **Yes (only writer)** |
| `halo` | Aurora dark-glass Qt 6/QML control centre (live keyboard preview, colour lab, ambient bar, profiles), system tray, single-instance via `QLocalServer` | **Never** |
| `halo-ambient` | Portal ScreenCast + PipeWire capture, sparse `32×18` saturation-weighted 4-strip sampler | **Never** |
| `halo --apply` | Reapplies saved state via daemon (or directly if daemon is stopped) | Only if daemon stopped |
| `halo --off` | Sends safe Off packet via daemon (or directly if daemon is stopped) | Only if daemon stopped |
| `halo --probe` | Read-only HID enumeration diagnostics (writes nothing) | Read-only inspect |

---

## Ambient mode (screen-reactive lighting)

Screen-reactive lighting without burning your CPU or touching your privacy:

- **Capture path:** `org.freedesktop.portal.ScreenCast` v6 (`MONITOR`, `cursor_mode=1` Hidden, `persist_mode=2`) + `libpipewire-0.3` (`1.6.12`). Prefers `pipewire-serial` (`PW_KEY_TARGET_OBJECT`) with node ID fallback.
- **Persistent token:** Single-use rotated `restore_token` saved atomically to `$XDG_CONFIG_HOME/halo/ambient.json` with mode **`0600`** so you are not prompted every time.
- **Zero frame storage / zero network:** Sparse strided sampling (`32×18` grid = 576 samples/frame) directly off CPU-mappable `MemFd`/`MemPtr` buffers. Frames are never copied, saved, logged, or transmitted.
- **Hard 20 FPS cap:** Drops frames arriving `< 50 ms` apart before reading a single pixel.
- **Colour math:** Splits into 4 vertical strips, favours vivid saturated colours (`0.02 + sat^1.5 × (0.15 + 0.85 × val)`) over washed-out grey averages, applies exponential smoothing (**Smoothness**) and clamping (**Intensity**).
- **Zero state pollution:** Sent via `SetLiveColors(QStringList)` and **never written to `state.json`**. Stopping Ambient, turning Power Off, sleeping, revoking sharing, or crashing the helper immediately calls `ClearLiveColors()` and restores your saved colours.
- **Measured sampler CPU** (`1920×1080` `BGRx`, 2,000 frames, `-O2`): `25.3 µs/frame` → **`0.05%` of one core at 20 FPS**. *(Live KWin + PipeWire IPC overhead varies by desktop activity; measure with `pidstat -p "$(pgrep -d, -f halo)" 1 10`.)*

> **Resume caveat (portal limitation):** `org.freedesktop.portal.ScreenCast` v6 has no `no_prompt` flag — if a saved `restore_token` is revoked or invalidated, `Start` falls back to prompting the user. On resume, Halo only attempts `--silent-restore` when a saved token exists and cancels the request after `1.5 s` if it does not restore silently, staying stopped and explaining why in the UI.

---

## Install, run & uninstall

### Prerequisites (Fedora)

```bash
sudo dnf install cmake ninja-build gcc-c++ pkgconf-pkg-config hidapi-devel \
    qt6-qtbase-devel qt6-qtdeclarative-devel pipewire-devel
```

### Build & test

```bash
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

*(Builds with `-Wall -Wextra -Wpedantic` and zero compiler warnings; PipeWire/SPA C headers are isolated inside scoped `#pragma GCC diagnostic` guards.)*

### Install

Run **as your normal user** (never `sudo bash packaging/install.sh`). The script invokes `sudo` only for `/usr/local/bin/halo`, `/usr/local/bin/halo-ambient`, `/etc/udev/rules.d/70-halo.rules`, and `udevadm`:

```bash
bash packaging/install.sh
```

What it sets up:
1. Installs `/usr/local/bin/halo` and `/usr/local/bin/halo-ambient`.
2. Installs `/etc/udev/rules.d/70-halo.rules` (must sort before `73-seat-late.rules` so `TAG+="uaccess"` works!) and reloads/triggers `048d:c993` hidraw nodes.
3. Installs `~/.local/share/applications/io.github.halo.desktop` and hicolor PNG icons (`32×32` through `512×512`), refreshing the desktop, icon, and KDE (`kbuildsycoca6`) caches.
4. Installs, enables, and starts `~/.config/systemd/user/halo.service` (`PartOf=graphical-session.target`).
5. Automatically migrates legacy `loq-rgb` installs (stops `loq-rgb.service`, cleans up old files, and copies `~/.config/loq-rgb/` → `~/.config/halo/` if the new config dir doesn't exist yet).

### Uninstall

```bash
bash packaging/uninstall.sh
```

Removes both binaries, the udev rule, systemd user unit, desktop entry, and icons, while **keeping your saved config** in `~/.config/halo/`.

---

## CLI & D-Bus reference

### CLI

| Command | Behaviour |
|---|---|
| `halo` | Launch GUI and system tray (second launch raises existing window) |
| `halo --daemon` | Run headless single-writer daemon |
| `halo --apply` | Reapply saved state (via daemon if running, else directly) |
| `halo --off` | Turn lights off (static `#000000`, brightness `0x01`) |
| `halo --probe` | Read-only HID enumeration diagnostics (writes nothing) |
| `halo --write-golden` | Diagnostic: static red all zones, speed 1, high |
| `halo --write-zones` | Diagnostic: Z1 red, Z2 green, Z3 blue, Z4 yellow |
| `halo --write <static\|breath\|wave\|smooth>` | Diagnostic one-shot write (`--speed`, `--brightness`, `--dir`, `--color`, `--colors`, `--dry-run`) |

### Session D-Bus (`io.github.halo` at `/io/github/halo`)

| Member | Type | Notes |
|---|---|---|
| `GetState()` | Method → `s` | Returns compact JSON of current desired state |
| `SetState(json)` | Method → `b` | Strictly validated (`schemaVersion: 1`, clamped ranges, `#RRGGBB`); saves debounced 250 ms |
| `Reapply()` | Method → `b` | Re-sends desired state (useful after `Fn+Space` changes lights behind Halo's back) |
| `SetPower(on)` | Method → `b` | Toggles lighting while preserving zone colours; turns off Ambient when `false` |
| `SetLiveColors(zones)` | Method → `b` | 4× `#RRGGBB` live override; **never writes to `state.json`** |
| `ClearLiveColors()` | Method | Clears live override and restores desired state |
| `SetAmbient(enabled)` | Method → `b` | Starts / stops isolated `halo-ambient` helper |
| `SetAmbientParams(smoothness, intensity)` | Method → `b` | Saves to `ambient.json` (`0600`) and streams live over stdin to helper |
| `DeviceStatus` | Read-only Property `s` | `connected`, `not_found`, `permission_denied`, `disconnected`, `error`, `unknown` |
| `AmbientStatus` | Read-only Property `s` | JSON status (`active`, `state`, `message`, `smoothness`, `intensity`, `hasToken`) |
| `StateChanged(json)` / `DeviceStatusChanged(status)` / `AmbientChanged(json)` | Signals | Live UI & tray synchronization |

---

## Hardware protocol (ITE 8295, `048d:c993`)

33-byte HID **feature** report on interface 0 (`usage_page = 0xFF89`, `usage = 0x00CC`). Matched strictly on VID, PID, usage page, and usage — Halo **never** probes by writing to other interfaces.

| Byte(s) | Meaning |
|---|---|
| `0` | `0xCC` report ID |
| `1` | `0x16` command |
| `2` | Effect: `0x01` static, `0x03` breath, `0x04` wave, `0x06` smooth |
| `3` | Speed: `0x01`–`0x04` |
| `4` | Brightness: `0x01` low, `0x02` high |
| `5–16` | R, G, B for zones 1–4 (left → right; zeroed for wave & smooth) |
| `17` | `0x00` |
| `18`, `19` | Wave direction (set exactly one to `0x01` for wave, both `0x00` otherwise; `kWaveByteLeftToRight = 18`, `kWaveByteRightToLeft = 19`) |
| `20–32` | `0x00` |

- **Golden packet** (static red, all zones, speed 1, high):
  `CC 16 01 01 02 FF 00 00 FF 00 00 FF 00 00 FF 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00`
- **Off packet:** `static`, speed `1`, brightness `0x01` (low), all RGB `0x00` (does not rely on brightness `0x00`).
- **Write check:** succeeds only if `hid_send_feature_report` returns `33`.

---

## Security & permissions disclosure

Linux `uaccess` ACLs apply to the entire `/dev/hidrawN` character device node, not to a single HID report ID.

Decoding `/sys/class/hidraw/hidraw1/device/report_descriptor` (179 bytes, `048d:c993` interface 0) shows **five** top-level collections sharing `/dev/hidraw1`:

| Report ID | Usage Page | Usage | Reports | Notes |
|---|---|---|---|---|
| `0x5A` | `0xFF89` | `0x10` | Feature, 16 B | Unknown vendor protocol |
| `0x07` | `0xFF89` | `0x07` | Feature, 191 B | Unknown vendor protocol |
| `0xCC` | `0xFF89` | `0xCC` | Feature, 32 B (+ ID = 33 B) | RGB control (**only report Halo writes**) |
| `0x01` | `0x01` (Generic Desktop) | `0x06` (Keyboard) | Input: 8-bit mods + 1 pad + 12 B array + 224-bit NKRO; Output: 5-bit LEDs + 3 pad | Full NKRO keyboard collection |
| `0x05` | `0x0C` (Consumer) | `0x01` (Consumer Control) | Input: 16-bit `0xFF00..0xFF10` | Vendor Fn / hotkey / media events |

What that means:
- Any process running as your **active physical seat user** can open `/dev/hidraw1` and read reports `0x01`/`0x05` (if firmware emits them there) or write Output `0x01` and Feature `0x5A`/`0x07`. Normal typing produced no output during `timeout 10 xxd /dev/hidraw1` (consistent with the internal keyboard using PS/2/i8042), **but Fn, media, and special keys were not ruled out**.
- `packaging/70-halo.rules` matches `ATTRS{idVendor}=="048d", ATTRS{idProduct}=="c993"`, which also grants `uaccess` to `/dev/hidraw2` (interface 1, vendor `0xFFC2:0x0004`, 64 B Feature/Output, no input reports). Halo never opens `/dev/hidraw2`. To scope strictly to interface 0, add `ENV{ID_USB_INTERFACE_NUM}=="00"` and re-verify after reboot.
- Uses `TAG+="uaccess", MODE="0660"` (never `0666`) — SSH sessions and other local users do not get access.

---

## Known limit & verification status

**Known limit:** `halo.service` starts at graphical login (`graphical-session.target`), so keyboard colours are **not** restored at the boot splash or login screen.

### Hardware & software status

| Area | Status |
|---|---|
| Unit tests (`tst_packet`, `tst_state`, `tst_controller`, `tst_ambient`) | **VERIFIED** (`4/4` passing via `ctest`) |
| Compiler warnings (`-Wall -Wextra -Wpedantic`, GCC 16.2.1) | **VERIFIED** (0 warnings) |
| `halo_qmllint` (non-context-property warnings) | **VERIFIED** (0 warnings) |
| Golden packet, 4-zone left→right order, breath, wave, smooth, Off | **VERIFIED** on `048d:c993` |
| GUI states (static, wave, power off, daemon offline, 900 px min width) | **VERIFIED** via offscreen captures + live desktop capture on Fedora 45 / KDE Plasma 6 |
| Install, D-Bus `SetState`, post-reboot `uaccess` ACL & colour restore | **VERIFIED** on Fedora 45 / KDE Plasma 6 |
| Single suspend/resume cycle (sleep → resume → +2 s reapply) | **VERIFIED** via journal |
| Ambient sampler math & 20 FPS cap (`0.05%` 1-core @ 1080p) | **VERIFIED** (unit tests + benchmark) |
| Live Ambient portal capture, `restore_token` rotation, resume, live CPU | **UNVERIFIED** (test via GUI after install) |
| Flipped wave direction (`byte 18 = LTR`, `byte 19 = RTL`) | **UNVERIFIED** after reinstall |
| Lid close suspend/resume | **UNTESTED** (avoided on test laptop due to dual-boot black screen issues) |
| 5× consecutive suspend/resume cycles, hibernate, `uninstall.sh` end-to-end | **UNTESTED** |
| `halo --apply` with/without daemon & live invalid D-Bus rejection | **UNTESTED** |

---

## Troubleshooting

```bash
# Check daemon health & recent logs
systemctl --user status halo.service
journalctl --user -u halo.service -n 40 --no-pager

# Read-only device & permission check (writes nothing)
halo --probe
ls -la /dev/hidraw*
getfacl /dev/hidraw1

# Measure live Ambient CPU usage
pidstat -p "$(pgrep -d, -f halo)" 1 10

# Inspect config files
ls -la ~/.config/halo/

# After rebuilding/reinstalling, restart the GUI to load new QML
# (a second launch only raises the running window; this leaves the daemon up)
pkill -f '^/usr/local/bin/halo$' && nohup halo >/dev/null 2>&1 &
```

---

<div align="center">

**Built for Lenovo LOQ (`048d:c993`) • Fedora KDE Plasma 6 • Wayland**

</div>
