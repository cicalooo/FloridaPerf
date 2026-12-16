#!/bin/bash
# Build FloridaPerf (Base PS5 · 120 Hz HDR · FSR3 2x/3x/4x + MOTION 2x; FSR4.1 upscaling included when fsr4_f4_data.h is present)
# and the single-file loader payload (payloads/floridaperf.elf). Run toolchain/setup.sh first; set PS5SX2=<checkout>.
set -euo pipefail
TC="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; REPO="$TC/.."; M3="$REPO/native/m3b3"
(
  . "$TC/env.sh"
  export G6_NO_LSFG=1 G6_MULTIGEN=1 G6_INLINE=1 G6_MVFG=1
  if [ "${G6_FSR4_F4:-}" != 0 ] && { [ -f "$M3/fsr4/fsr4_f4_data.h" ] || [ -n "${RUN14:-}" ] || [ "${G6_FSR4_F4:-0}" = 1 ]; }; then
    export G6_FSR4_F4=1 G6_FSR4_FG=1
  else
    export G6_FSR4_F4=0 G6_FSR4_FG=0
  fi
  bash "$M3/check_spv_headers.sh" >/dev/null 2>&1 || bash "$M3/gen_mvfg_spv_h.sh"
  bash "$M3/setup.sh" > /dev/null
  bash "$M3/build-lsfg.sh" > "$TC/module-build.log" 2>&1 || { tail -20 "$TC/module-build.log"; exit 1; }
  cp /tmp/g6mod/lsfg/mod-native.elf "$M3/vk.bin"
  (cd "$M3" && "$LLD" -m elf_x86_64 -r -b binary -o vk_blob.o vk.bin)
  file_size() { stat -c %s "$1" 2>/dev/null || stat -f %z "$1"; }
  sha256_short() { (sha256sum "$1" 2>/dev/null || shasum -a 256 "$1") | cut -c1-8; }
  echo "module $(sha256_short "$M3/vk.bin") ($(file_size "$M3/vk.bin") bytes, fsr4=$G6_FSR4_F4)"
)
bash -n "$REPO/native/one/build.sh" >/dev/null
ONE_OUT=floridaperf-oneshot.elf bash "$REPO/native/one/build.sh" | tail -5
PAYLOAD="$REPO/payloads/floridaperf-oneshot.elf" OUT=floridaperf.elf bash "$REPO/native/auto/build.sh"
