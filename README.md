# X1C13 SmartAudio

Custom **PipeWire** speaker DSP engine, live terminal controller (`x1audio`), and native **KDE Plasma 6** system tray app (`x1audio-tray`) tuned specifically for the **Lenovo ThinkPad X1 Carbon Gen 13** (`21NS`/`21NT`, Intel Lunar Lake `sof-soundwire`, Realtek `RT713` + `RT1318`).

It brings rich, chassis-resonant bass, clean midrange, airy under-keyboard highs, subtle stereo width, and **zero compressor pumping or clipping** to Linux — attaching transparently **only** to the built-in speakers while automatically bypassing headphones, HDMI, Bluetooth, and USB audio interfaces.

## Why a custom DSP instead of raw OEM Dolby XML?

On Windows, the ThinkPad X1 Carbon Gen 13 runs **Dolby Atmos DAX3** *in series* with Realtek's closed-source **SmartAmp (IV-sense)** speaker DSP inside Intel SST. On Linux, the open SOF topology (`sof-lnl-rt713-l0-rt1318-l1-2ch.tplg`) drives the `rt1318` amplifier raw without Realtek's SmartAmp calibration.

Applying the extracted Windows Dolby XML (`SOUNDWIRE_MAN_025D_FUNC_1318_SUBSYS_233917AA.xml`) directly to raw Linux speakers creates three audible artifacts:
1. A steep **100 Hz 24 dB/oct** high-pass cut that removes the chassis bass resonance;
2. A **+6.5 to +7.3 dB** hump in the **1–3.5 kHz** midrange;
3. A **−10 to −13.4 dB** drop across **4.7–14 kHz**, compounded by the Gen 13's under-keyboard speaker placement.

**X1C13 SmartAudio** replaces that mismatched curve with a clean, zero-pumping PipeWire LV2 graph engineered directly for the raw Linux `rt1318` output, with real-time parameter updates via `pw-cli` (no PipeWire restarts, no audio dropouts).

## Features

- **Native PipeWire smart filter** (`libpipewire-module-filter-chain` + WirePlumber `filter.smart`) — attaches automatically **only** to `HiFi__Speaker__sink`. Headphones, HDMI, Bluetooth, and external USB DACs/interfaces are untouched.
- **Zero pumping, zero clipping** — verified on live speaker monitor captures (`−2.04 dBFS` peak, `14.2 dB` crest factor, `0.000%` clipping, `0` limiter hits).
- **Live real-time tuning (native C++ / `libpipewire-0.3`)** — adjusts every EQ band, bass/air harmonics, stereo width, HPF cutoff, and preamp gain directly over PipeWire's binary SPA POD socket (zero Python, zero `pw-cli`/`pw-dump` subprocesses, zero audio dropouts).
- **Instant A/B Bypass** — toggles all 6 DSP stages on/off in <1 ms mid-song for fair comparison.
- **Native C++ Qt6 KDE Plasma 6 tray applet (`x1audio-tray`)** — ~17 MB RAM, `StatusNotifierItem` with dynamic ON/OFF icon, left-click settings window, middle-click instant A/B toggle, right-click preset menu, single-instance socket, EN/RU auto-locale, and KDE autostart.
- **Native C++ `ncurses` TUI & CLI (`x1audio`)** — ~200 KB binary, instant startup, scriptable CLI for headless or tiling-WM setups.

## Signal Chain

```
PipeWire Audio → [eq] → [bass] → [exciter] → [mbc (preamp)] → [stereo] → [limiter] → RT1318 Speaker
```

| Stage | LV2 Plugin | Role (Default `music` Tuning) |
|---|---|---|
| `eq` | `lsp para_equalizer_x16_lr` | 65 Hz 12 dB/oct HPF; +9.0 dB @ 135 Hz (chassis bass); +3.0 dB @ 210 Hz (punch); −2.5 dB @ 480 Hz (cavity mud); −1.5 dB @ 1.6 kHz (smooth mids); +3.0 dB @ 4.2 kHz (presence); +6.0 dB Hi-Shelf @ 7.5 kHz (under-keyboard air) |
| `bass` | `calf BassEnhancer` | Subtle low-end harmonics strictly below `125 Hz` (`drive = 4.0`, `+4.0 dB`) — stays below the `160–220 Hz` snare body to keep drums clean |
| `exciter` | `calf Exciter` | Delicate high-frequency air harmonics (`6.5–16 kHz`, `drive = 2.5`, `+6.0 dB`) |
| `mbc` | `lsp mb_compressor_stereo` | Per-band compression bypassed (`ce_0..3 = 0`) for zero pumping; serves as clean `Preamp / Headroom` stage (`−3.0 dB`) |
| `stereo` | `calf StereoTools` | Gentle spatial widening (`+10%` stereo base) |
| `limiter` | `lsp limiter_stereo` | Transparent brickwall safety net (`−0.5 dBFS`, `alr = 0`, `lk = 5 ms`, `at = 5 ms`, `rt = 20 ms`) |

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for detailed acoustic reasoning, verification measurements, and PipeWire routing notes.

## Requirements

- **PipeWire** (`libpipewire-0.3`) + **WirePlumber ≥ 0.5** (for `filter.smart` per-sink routing)
- **LSP LV2 plugins** (`para_equalizer_x16_lr`, `mb_compressor_stereo`, `limiter_stereo`)
- **Calf LV2 plugins** (`BassEnhancer`, `Exciter`, `StereoTools`)
- **C++20 compiler** (`g++` / `clang++`), `make`, `pkg-config`, and `ncurses` headers
- **Qt6** (`qt6-base`, optional — for the native C++ KDE Plasma 6 system tray app `x1audio-tray`)

### Install Dependencies

**Arch Linux / EndeavourOS / Manjaro:**
```bash
sudo pacman -S lsp-plugins-lv2 calf lilv-tools qt6-base base-devel
```

**Fedora:**
```bash
sudo dnf install lsp-plugins-lv2 lv2-calf-plugins pipewire-module-filter-chain-lv2 lilv pipewire-devel ncurses-devel qt6-qtbase-devel gcc-c++ make
```

**Debian / Ubuntu:**
```bash
sudo apt install lsp-plugins-lv2 calf-plugins lilv-utils libpipewire-0.3-dev libncurses-dev qt6-base-dev g++ make pkg-config
```

## Installation

### From Source (Any Distro)

```bash
git clone https://github.com/vaderhatt/x1c13-smartaudio.git
cd x1c13-smartaudio
./install.sh
```

The installer:
1. Checks that all required LV2 plugins are present;
2. Auto-detects your internal speaker PipeWire sink (override with `X1AUDIO_TARGET_SINK=<node.name> ./install.sh`);
3. Installs `X1C13_Audio.conf` into `~/.config/pipewire/pipewire.conf.d/`;
4. Installs `x1audio` and `x1audio-tray` into `~/.local/bin/`, plus the SVG icon, KDE desktop entry, and KDE autostart entry;
5. Restarts PipeWire (preserving current speaker volume) and launches the tray applet.

### Arch Linux (PKGBUILD / AUR)

A ready-to-build Arch `PKGBUILD` lives in `packaging/aur/`:

```bash
cd packaging/aur
makepkg -si
x1audio setup
```

`x1audio setup` auto-detects your speaker sink, installs your per-user `~/.config/pipewire/pipewire.conf.d/X1C13_Audio.conf` (so **Save** in the tray never needs root and PipeWire never double-loads configs), and restarts PipeWire while preserving speaker volume.

### Uninstall

```bash
./uninstall.sh         # source install
# or, for package installs:
x1audio remove && sudo pacman -R x1c13-smartaudio
```

## Usage

### KDE Plasma Tray (`x1audio-tray`)
- **Left-click** tray icon — open / hide the live settings window;
- **Middle-click** tray icon — instant **A/B Bypass** (ON ↔ OFF without stopping playback);
- **Right-click** tray icon — presets (`Music`, `Chassis+`, `Movie`, `Voice`, `Flat`), A/B toggle, save, quit;
- **Save** button — writes your current live sliders directly into `~/.config/pipewire/pipewire.conf.d/X1C13_Audio.conf` so they persist across reboots.

### Terminal TUI & CLI (`x1audio`)
```bash
x1audio                        # Open interactive curses TUI (↑/↓ select, ←/→ adjust, Space A/B, 1-5 presets, s save)
x1audio setup                  # Auto-detect speaker sink, install user PipeWire config, and restart PipeWire
x1audio remove                 # Remove user PipeWire config and restart PipeWire
x1audio status                 # Print current live values
x1audio toggle                 # Instant A/B bypass toggle
x1audio preset chassis --save  # Switch preset live and persist to config
x1audio set sub 10.5 air 7.0   # Adjust specific parameters live
x1audio save                   # Persist current live state to X1C13_Audio.conf
```

`x1audio-tray` automatically selects English or Russian UI based on your system locale (`--lang en` or `--lang ru` overrides it).

### Built-in Presets

| Preset | Sub (135 Hz) | Bass (210 Hz) | SmartBass | Mud (480 Hz) | Mids (1.6 kHz) | Presence (4.2 kHz) | Air (7.5 kHz+) | Sparkle | Width | Preamp | HPF |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `music` | +9.0 dB | +3.0 dB | +4.0 dB | −2.5 dB | −1.5 dB | +3.0 dB | +6.0 dB | +6.0 dB | 10% | −3.0 dB | 65 Hz |
| `chassis` | +13.0 dB | +4.0 dB | +5.5 dB | −3.0 dB | −2.0 dB | +2.5 dB | +7.0 dB | +3.0 dB | 30% | −4.5 dB | 58 Hz |
| `movie` | +10.5 dB | +3.5 dB | +5.0 dB | −2.0 dB | 0.0 dB | +3.5 dB | +6.0 dB | +3.0 dB | 45% | −3.5 dB | 62 Hz |
| `voice` | +2.0 dB | +1.0 dB | 0.0 dB | −3.5 dB | +1.5 dB | +4.0 dB | +3.0 dB | +1.0 dB | 10% | −1.0 dB | 90 Hz |
| `flat` | 0.0 dB | 0.0 dB | 0.0 dB | 0.0 dB | 0.0 dB | 0.0 dB | 0.0 dB | 0.0 dB | 0% | 0.0 dB | 80 Hz |

## Troubleshooting

- **Filter not appearing in `wpctl status`:** Validate the config with `spa-json-dump ~/.config/pipewire/pipewire.conf.d/X1C13_Audio.conf` and verify all 6 LV2 plugins load with `lv2info`.
- **Clipping on very loud tracks:** Lower **Preamp / Headroom** by 1–2 dB (e.g., `−4.0 dB`) and compensate with the hardware speaker volume slider.
- **Speaker rattle on heavy sub-bass movies/EDM at 95–100% volume:** Raise **Sub-Sonic HPF Cutoff** from `65 Hz` to `72–76 Hz`.
- **Using on another laptop:** Run `X1AUDIO_TARGET_SINK=<your-speaker-sink> ./install.sh` (find your sink name via `pw-cli ls Node | grep alsa_output`) and tune live in `x1audio` / `x1audio-tray`.

## License

[MIT](LICENSE)
