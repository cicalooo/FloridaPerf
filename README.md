# FloridaPerf

Base PS5 · 120 Hz · 1440p · HDR ON performance & frame-generation payload built ahead of `ps5-mvfg` and `ps5-vicefx` (`GPL-3.0-or-later`).

## Scope

- **Target hardware**: Base PS5 only (no PS5 Pro / PSSR / 4K output paths).
- **Display**: 120 Hz output across every preset and mode, 1440p presentation, HDR 10-bit PQ working across all frame generation paths (`FSR3` SW/HW10 resolve, `MOTION` 2x, `RCAS`). No 60 Hz modes or SDR-only `true1440p` branches.
- **Upscaling & Frame Generation**:
  - **FSR 4.1.2 / FSR4-SOLIZ LITE upscaling** (`G6_FSR4_F4=1` when `RUN14` weights are provided) with **Base PS5 1440p-only memory reservation** (`f5_tier_base_ps5`), saving ~118 MiB over dual-tier reservations.
  - **FSR 3.1 Frame Generation** (default generator, zero `Lossless.dll`) for **2x** (`40→80`, `30→60`) and **bonus 3x (`40→120`) / 4x (`30→120`)**, plus **MOTION (2x)** fallback. (FSR4 is upscaling-only; no FSR4 FG exists.)
- **GTA VI-centric built-in patches only**: skip intro, motion blur off, lighter shadows (default on for Base PS5 headroom), dynamic weather / story weather fix, GPU memory headroom, close-game fix, FOV (`110`–`140%`), hidden Graphics menu tab, and built-in `gfxtab` / `seriess` lowering. Zero custom XML patch loader.

## Modes & Presets

| Preset / Mode | Base FPS | FG | Output | Notes |
|---|---:|---|---|---|
| **`40→80 PERF`** *(default)* | 40 VRR | 2x (`FSR3`) | 120 Hz 1440p HDR (1080p render) | LATE timing, `HUD ALWAYS`, lighter shadows ON |
| `30→60 SMOOTH` | 30 | 2x (`FSR3`) | 120 Hz 1440p HDR (1080p render) | Each image held 2 vblanks for steady pacing |
| `30→60 QUALITY` | 30 | 2x (`FSR3`) | 120 Hz 1440p HDR (native 1440p) | Full native resolution, game shadows |
| `40→120 3X` *(bonus)* | 40 | 3x (`FSR3`) | 120 Hz 1440p HDR (1080p render) | Opt-in 3x frame generation |
| `30→120 4X` *(bonus)* | 30 | 4x (`FSR3`) | 120 Hz 1440p HDR (1080p render) | Opt-in 4x (`FSR4` + x4 store, else falls back cleanly to `30→60`) |
| `OFF` | 30 | Off | 120 Hz 1440p HDR | Shipped 30 fps rate |

## Host Verification

```bash
bash native/m2r/tests/run_hook_fw_test.sh
bash native/one/tests/run_profiles_test.sh
bash native/one/tests/run_settings_test.sh
bash native/one/tests/run_report_test.sh
bash native/m3b3/tests/run_pacing_test.sh
bash native/m3b3/tests/run_me_barrier_test.sh
bash native/m3b3/tests/run_ev_ring_test.sh
bash native/m3b3/tests/run_present_guard_test.sh
bash native/m3b3/tests/run_menu_fps_test.sh
bash native/m3b3/tests/run_menu_test.sh
bash native/m3b3/fsr4/tests/run_f5_test.sh
```

See [BUILD.md](BUILD.md) for cross-compiling the resident always-listening `payloads/floridaperf.elf` (suitable for autoboot; continuously re-arms across GTA VI launches, closes, and reopens) with a PS5 payload SDK.
