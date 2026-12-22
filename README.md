# FloridaPerf

**Base PS5 · 120 Hz · 1440p · HDR ON** frame generation, upscaling, and performance payload for **GTA VI**.

FloridaPerf targets **Base PS5** displays running at **120 Hz / 1440p HDR**. It combines **AMD FSR 3.1** frame generation with the game's own **TAA** upscaling (`1080p → 1440p`; FSR 4.1.2 stays in the menu), simplified **PS5 Mode** / **Performance** graphics presets, **120 Hz** map and pause menus, clean **Share / Home** direct-flip handoff, and a lightweight HUD-aligned **FloridaPerf Stats** overlay inside a single resident always-listening payload (`floridaperf.elf`, process name `FloridaPerf`).

---

## Quick Start & Installation

1. **PS5 Display Requirements**: Set the PS5 video output to **120 Hz**, **1440p**, and **HDR ON**.
2. **Download Release Files** from [Releases](../../releases):
   - **`floridaperf.elf`** *(recommended)* — resident always-listening payload for autoboot (`autoload`).
   - **`floridaperf-oneshot.elf`** — manual single-launch payload if you do not use autoboot.
   - **`settings.txt`** *(optional)* — pre-configured default matching [`config/settings.txt`](config/settings.txt).
3. **Install**:
   - Place `floridaperf.elf` in your PS5 payload autoloader (or send `floridaperf-oneshot.elf` manually before launching GTA VI).
   - *(Optional)* Upload `config/settings.txt` via FTP to `/data/ps5-fg/settings.txt`. If skipped on a clean console, FloridaPerf automatically initializes the exact same `60FPS+ PERF` defaults on first launch.
4. **Play**: Start GTA VI and press **`L1 + R1 + Touchpad`** anytime to adjust settings or toggle the Stats overlay.

---

## Modes & Presets

### Frame Generation Modes
| Mode | Output Rate | Behaviour |
|---|---|---|
| **`60FPS+`** *(default)* | 120 Hz HDR | Unlocked base framerate with **2x FSR3** frame generation and VRR smoothing |
| **`60FPS`** | 120 Hz HDR | Locked `30→60` pacing (**2x FSR3**, each real frame held 2 vblanks) |
| **`OFF`** | 120 Hz HDR | Frame generation off; native direct-flip restored |

### Built-in Presets & Graphics Modes
| Preset | Mode | Graphics Mode | Upscaling & Notes |
|---|---|---|---|
| **`60FPS+ PERF`** *(default)* | `60FPS+` | `PERFORMANCE` | `1080p → 1440p` **GAME TAA**, `LATE`, `HUD ALWAYS`, `70°C` fan, Story weather fix, Stats ON |
| **`60FPS SMOOTH`** | `60FPS` | `PERFORMANCE` | `1080p → 1440p` **GAME TAA**, locked `30→60` pacing |
| **`60FPS PS5`** | `60FPS` | `PS5 MODE` | Native `1440p`, stock PS5 graphics settings |

> **Graphics Modes** (`PERFORMANCE` vs `PS5 MODE`): `PS5 MODE` keeps stock PS5 settings; `PERFORMANCE` applies Base PS5 lowered shadow/effect settings (`patch-seriess` + `patch-lightgfx`) on next launch for higher frame headroom.

---

<details>
<summary><strong>Features & Technical Highlights</strong></summary>

- **Resident Always-Listening Autoboot (`floridaperf.elf`)**: Single ELF with no launch wait timeout. Hooks GTA VI automatically on launch and re-arms across game closes and relaunches (`floridaperf-oneshot.elf` is also provided for single-session manual loading).
- **FSR 3.1 Frame Generation + MOTION 2x**:
  - Defaults to **FSR3 2x** (`60FPS+` unlocked base + 2x FG or `60FPS` locked 30→60), with a **MOTION 2x** fallback. One generated frame per real frame is the most any mode runs. No `Lossless.dll` / LSFG code paths.
  - Full **10-bit PQ HDR** pipeline across frame interpolation and sharpening (`RCAS`), with moving shadows and the road behind cars generated rather than held from a real frame, also when the base frame rate varies.
- **FSR 4.1.2 LITE / FULL Upscaling (1080p → 1440p), optional**:
  - Not the default: on a Base PS5 FULL took about 4 ms more GPU time a frame than GAME TAA, which also looked better.
  - Starts at a game launch only: pick it in the menu, then restart the game. Its 168 MiB are reserved only then; with GAME TAA or OFF at launch that memory stays with the game. LITE and FULL switch live once FSR4 runs.
  - Keeps 1440p-output chains only, skipping redundant game TAA under FSR4 (`fsr4-skip-taa`) and stabilizing `L3 + R3` Focus and vehicle-scan effects.
- **Direct-Flip Share & Home Button Handoff**: Automatically restores native direct-flip when system UI is active (`Share` capture, `Home` switcher) or when switched to `OFF`, preventing stale generated-frame captures.
- **120 Hz Paused & Map Menus**: Uncapped 120 Hz menu pacing (`menufps-120`) with reduced transition stutter when entering or leaving the map screen.
- **In-Game Menu & FloridaPerf Stats Overlay**:
  - Small menu card at the right-centre of the screen, in the stats card's style, opened via **`L1 + R1 + Touchpad`**.
  - Compact **FloridaPerf Stats** card aligned under GTA VI's top-left status bars showing base/output FPS, 1% low, live frametime graph, CPU/GPU/SoC temperatures, fan speed, and power draw.
- **GTA VI-Centric Patches & Thermal Control**:
  - **70°C fan target** (`fan-70`), skip intro logos (`patch-skipintro`), motion blur off (`patch-noblur`), Story weather fix (`patch-weather-story`), close-game fix (`patch-closefix`), and simplified graphics lowering (`PERFORMANCE` vs `PS5 MODE`). Zero custom XML patch loader.

</details>

<details>
<summary><strong>In-Game Menu Controls</strong></summary>

| Input | Action |
|---|---|
| **`L1 + R1 + Touchpad`** | Open / close the FloridaPerf in-game menu |
| **`Up / Down`** | Select setting |
| **`Left / Right / Cross`** | Change value; on `Tuning`, `Upscaling` or `Patches`: open that page (`Right / Cross`) |
| **`Circle`** | Back to the first page, or close the menu |

</details>

<details>
<summary><strong>Configuration (<code>/data/ps5-fg/settings.txt</code>)</strong></summary>

FloridaPerf mirrors all active `/data/ps5-fg-*` switches into **`/data/ps5-fg/settings.txt`**. You can configure settings either from the in-game menu or by editing `settings.txt` over FTP:

- `name` — switch enabled
- `#name` — switch disabled (remove `#`, no space before name)
- `## ...` — comment / description

On launch, FloridaPerf compares `/data/ps5-fg/settings.txt` against `settings.applied` and applies only lines you changed, preserving changes made in the in-game menu. See [`config/settings.txt`](config/settings.txt) for the full commented default file (23 active switches matching the `60FPS+ PERF` default).

</details>

<details>
<summary><strong>Logs & Troubleshooting</strong></summary>

- **Loader & Runtime Logs**: `/data/ps5-framegen-logs/`
  - `ps5-fg-auto.txt` — resident autoboot watcher log
  - `ps5-fg-loader.txt` / `ps5-fg-loader-prev.txt` — hook, patch, and settings loader logs
  - `ps5-lsfg-run.txt` — frame generation runtime counters
- **Live Status**: `/data/ps5-fg-status.txt` reports live `fg=`, `eng=`, `base=`, `out=`, `hz=`, `hdr=`, `ups=`, `rin=`, `rout=`, and `gpu=` metrics.
- **Reset to Clean Defaults**: Delete `/data/ps5-fg-*` and `/data/ps5-fg/settings.*` over FTP, then relaunch `floridaperf.elf` and GTA VI.

</details>

<details>
<summary><strong>Building from Source & Host Checks</strong></summary>

See [BUILD.md](BUILD.md) for PS5 payload SDK prerequisites, optional FSR4 weights (`RUN14`), and build instructions (`bash toolchain/build-floridaperf.sh`).

Host verification checks (CI parity) can be run locally via the test scripts in `.github/workflows/host-checks.yml`, for example:

```bash
bash native/m3b3/check_spv_headers.sh
bash native/one/tests/run_profiles_test.sh
bash native/one/tests/run_settings_test.sh
bash native/m3b3/tests/run_menu_test.sh
bash native/m3b3/fsr4/tests/run_f5_test.sh
```

</details>

---

## Attribution & License

FloridaPerf is licensed under the **GNU General Public License v3.0 or later** (`GPL-3.0-or-later`); see [LICENSE](LICENSE).

Built upon and incorporating components from:
- **[`cicalooo/ps5-mvfg`](https://github.com/cicalooo/ps5-mvfg)** and **[`Swordpdf/ps5-mvfg`](https://github.com/Swordpdf/ps5-mvfg)** — PS5 frame generation hook, loader, and Vulkan runtime foundation
- **[`windystrife/ps5-vicefx`](https://github.com/windystrife/ps5-vicefx)** — FSR4 integration & GTA VI graphics research
- **AMD FidelityFX SDK** — FidelityFX Super Resolution (FSR 3.1 / FSR 4) shaders and compute passes (MIT)
- **Mihawk-99** — Mesa-derived PS5 Vulkan driver (`driver/`, `Copyright (C) 2026 Mihawk-99`)
- **DejaVu Fonts** — Embedded menu & stats overlay typeface (`third_party/dejavu-fonts/`)
