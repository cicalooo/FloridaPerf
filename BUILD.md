# Building FloridaPerf

Research/homebrew code for a jailbroken PS5 (`GPL-3.0-or-later`; see `LICENSE`). Because `driver/` links a Mesa-derived PS5 Vulkan driver (`Copyright (C) 2026 Mihawk-99`), keep copyright and `SPDX-License-Identifier` headers intact.

## Repository Layout

| Part | Path | Notes |
|---|---|---|
| Payload & resident autoboot | `native/one/`, `native/auto/`, `native/m2r/`, `native/m3b2/` | Produces resident `payloads/floridaperf.elf` (embeds `payloads/floridaperf-oneshot.elf`, no launch timer) |
| In-game module (FG, FSR4, FSR3, Menu) | `native/m3b3/` | No `Lossless.dll` / no LSFG shader code paths (`G6_NO_LSFG=1`) |
| PS5 Vulkan driver + archives | `driver/` | Source + prebuilt `driver/prebuilt/lib/*.a` |
| FSR 3.1 / MOTION / RCAS shaders | `native/m3b3/fsr3/`, `native/m3b3/*.comp` | Generated headers checked by `native/m3b3/check_spv_headers.sh` |
| Module SCE link tool | `native/tool/` | Built as `toolchain/bin/ps5-native-tool` |
| Toolchain wrapper | `toolchain/` | `setup.sh`, `env.sh`, `build-floridaperf.sh` |

## Prerequisites (supplied locally)

1. **LLVM + `ld.lld` + `llvm-objcopy`** targeting `x86_64-sie-ps5`.
2. **`PS5SX2`** checkout (`export PS5SX2=/path/to/PS5SX2`) for `ps5/proto/native/tooling`, `ehframe.ld`, and Khronos Vulkan headers.
3. **PS5 Payload SDKs** (`bash toolchain/setup.sh` fetches `v0.50` -> `toolchain/ps5-payload-sdk/` and `v0.42` -> `toolchain/sdk285/`, builds `libSceAgc` stubs and `ps5-native-tool`).
4. **Optional FSR4 weights** (`RUN14`): set `RUN14=/path/to/fsr4-weights` to build with `G6_FSR4_F4=1 G6_FSR4_FG=1` (enables FSR4-SOLIZ / FSR4 upscaling and bonus `30→120 4X` FSR3 store). Without `RUN14`, builds with `G6_FSR4_F4=0` (Game TAA + FSR3 2x/3x + MOTION 2x).

## Build

```bash
# 1. One-time local toolchain + AGC stub setup
bash toolchain/setup.sh

# 2. Build module + resident always-listening payload -> payloads/floridaperf.elf
#    (embeds payloads/floridaperf-oneshot.elf; no launch wait timeout, re-arms across close/reopen)
#    Omit RUN14 for Game TAA + FSR3; set RUN14=... for FSR4 upscaling + 4X support
PS5SX2=/path/to/PS5SX2 RUN14=/path/to/weights bash toolchain/build-floridaperf.sh
```
