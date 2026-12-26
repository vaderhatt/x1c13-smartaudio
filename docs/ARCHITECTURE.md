# Architecture & Acoustic Design Notes

## Target Hardware

- **Laptop:** Lenovo ThinkPad X1 Carbon Gen 13 (`21NS` / `21NT`)
- **Audio Controller:** Intel Core Ultra 200V Series (Lunar Lake) HD Audio (`sof-soundwire`, topology `sof-lnl-rt713-l0-rt1318-l1-2ch.tplg`)
- **Codecs / Amps:**
  - `sdw:0:0:025d:0713:01` (`rt713-sdca` / `rt712-sdca`) — Headset jack & DMICs
  - `sdw:0:1:025d:1318:01` (`rt1318-sdca`) — Stereo smart speaker amplifier driving two upward-firing under-keyboard speakers
- **PipeWire Speaker Sink:** `alsa_output.pci-0000_00_1f.3-platform-sof_sdw.HiFi__Speaker__sink`

## Why OEM Dolby XML Alone Misbehaves on Linux

Extracting the official Lenovo Windows audio driver (`n4ba128w.exe`, `SOUNDWIRE_MAN_025D_FUNC_1318_SUBSYS_233917AA.xml`) reveals an `audio-optimizer` curve with:

- `+8.0 / +9.0 / +7.0 dB` at `141 / 234 / 328 Hz`
- `+5.0 to +6.0 dB` across `1031–3000 Hz`
- `−4.0 / −3.0 / −2.0 dB` across `4688–13875 Hz`
- A 4th-order (`24 dB/oct`) high-pass filter at `100 Hz`
- A multiband regulator with thresholds down to `−16 dB` below `1.95 kHz` and `0 dB` above `1.95 kHz`

On Windows, this XML runs **on top of** Realtek's proprietary SmartAmp DSP (IV-sense voice-coil protection and low-frequency excursion boost) plus Dolby's dynamic Media-Intelligence (MI) steering and `volume-leveler-drc`.

On Linux, applying that static XML curve directly to an uncalibrated `rt1318` amplifier results in:
1. **Low loudness or pumping:** Peak-normalizing the `+10.4 dB` bass peak drops the rest of the spectrum by `−10.4 dB`; enabling `autogain` at `−26 dB` pulls normal music (`−14` to `−9` LUFS) down further.
2. **Muffled treble:** Relative to the `234 Hz` peak, `4.7–14 kHz` sits `−10` to `−13.4 dB` down, stacked on top of physical attenuation from the under-keyboard speaker placement.
3. **Snare distortion with stock SoundWire `BassEnhancer`:** Default SoundWire presets add `Calf BassEnhancer` at `drive = 10` (max saturation), `amount = +12 dB`, and `freq = 200 Hz` — which directly saturates the `160–220 Hz` snare drum fundamental.
4. **No chassis bass thump:** The `100 Hz` 24 dB/oct brickwall HPF plus regulator input-gain compression squashes physical low-end excursion in the `80–160 Hz` band.

## Engineering the Custom PipeWire Graph

### 1. Smart-Filter Per-Sink Isolation
`config/X1C13_Audio.conf` uses WirePlumber's `filter.smart` mechanism:

```spa
capture.props = {
    node.name = "effect_input.X1C13_Audio"
    media.class = "Audio/Sink"
    node.link-group = "X1C13_Audio_smart_filter"
    filter.smart = true
    filter.smart.name = "X1C13_Audio"
    filter.smart.target = {
        node.name = "alsa_output.pci-0000_00_1f.3-platform-sof_sdw.HiFi__Speaker__sink"
    }
    priority.session = -1
}
```

Applications continue targeting the normal **Speaker** sink with a single unified volume control. Because `Headphones`, `HDMI1–3`, Bluetooth, and USB audio devices (such as a Focusrite Scarlett 2i2) are separate sinks, they bypass the DSP graph automatically.

### 2. Eliminating Snare Dirt & Broadband Pumping
Two non-obvious DSP traps were caught via live `pw-record` PipeWire monitor captures and fixed:

- **Snare distortion:** Lowering `Calf BassEnhancer` scope to `125 Hz` (strictly below the `160–220 Hz` snare fundamental), reducing `drive` from `10.0` to `4.0`, and raising `limiter` lookahead/release (`lk = 5 ms`, `at = 5 ms`, `rt = 20 ms`) eliminated transient grit completely.
- **Volume pumping:** `lsp limiter_stereo` ships with `alr = 1` (Automatic Level Regulation) and `smooth = −5 dB`, which starts ducking the entire mix `5 dB` *below* the limiter threshold (`−6 dBFS`) with a `200 ms` release — causing measurable `−1` to `−4.3 dB` dips in mids/highs on every bass hit even when peaks stayed at `−2.7 dBFS`. Setting `alr = 0`, disabling per-band `mbc` compression (`ce_0..3 = 0`), and using negative **Preamp / Headroom** (`−3.0 dB` via `mbc:g_out`) completely eliminated pumping while keeping headroom clean.

### 3. Measured Output Verification
An 8-second capture (`398 × 20 ms` windows at `48 kHz` `f32`) of the live speaker sink monitor under the default `music` profile at `95%` speaker volume measured:

- **True Peak:** `−2.04 dBFS` (`0.7905`)
- **RMS:** `−16.27 dBFS` (**Crest Factor:** `14.2 dB`)
- **Hard Clipping (`> −0.1 dBFS`):** `0.000%`
- **Limiter Ceiling Hits (`> −0.5 dBFS`):** `0 / 398` (`0.000%`)
- **Flat-Topped Runs (`≥ 3` consecutive samples):** `0`
- **L/R Balance:** `−16.14 dBFS` / `−16.41 dBFS`, DC offset `< 0.0002`

## Live Control Without Restarting PipeWire

Both `src/x1audio.cpp` and `src/x1audio_tray.cpp` share `src/x1audio_core.hpp`, which connects directly to PipeWire via **`libpipewire-0.3`** (`pw_registry` + `pw_node_enum_params` + `pw_node_set_param`) with zero `pw-cli` or `pw-dump` subprocesses:

- **Direct binary SPA POD IPC:** Reads and updates `SPA_PARAM_Props` (`SPA_PROP_params`) directly over the PipeWire UNIX socket in `< 1 ms`.
- **Instant A/B Bypass** flips all 6 native plugin bypass ports (`eq:enabled`, `bass:bypass`, `exciter:bypass`, `mbc:enabled`, `stereo:bypass`, `limiter:enabled`) in a single `pw_node_set_param` call — zero audio interruption and zero PipeWire restarts.
- **Tray debouncing:** Slider drags in `x1audio-tray` are coalesced with a `12 ms` single-shot `QTimer` (~17 MB RAM total, no Python runtime).
- **Persistence:** `save_to_conf()` updates the exact numeric parameters inside `~/.config/pipewire/pipewire.conf.d/X1C13_Audio.conf` in place so edits survive reboots.
