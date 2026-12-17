#!/bin/bash
# Build m3b3c.elf: the loader payload that embeds the ps5vk module (mod-native.elf) as a raw binary and
# loads it into the game, resolving its ~297 imports. Reuses m3b2's threadblob + alloc_shared.
set -euo pipefail
SDK=${PS5_PAYLOAD_SDK:-$HOME/rps5/toolchain/ps5-payload-sdk}
LLVM_BIN=${LLVM_BIN:-$HOME/rps5/toolchain/LLVM-22.1.8-Linux-X64/bin}
export PATH=$LLVM_BIN:$PATH
export LLVM_CONFIG=$LLVM_BIN/llvm-config
export LD_LIBRARY_PATH=$HOME/rps5/shimlib:${LD_LIBRARY_PATH:-}
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
M2="$(cd "$HERE/../m3b2" && pwd)"
M2R="$(cd "$HERE/../m2r" && pwd)"  # reg_shared.h (the reghook's struct: pre-allocated module region)

# 0. the driver archives: the owner's local drv-203 if present, else the repo's vendored copy (driver/prebuilt; BUILD.md).
# Override VK to point at your own driver build.
VK_REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/driver/prebuilt"
if [ -z "${VK:-}" ]; then
  if [ -d "$HOME/drv-203/ps5vk-133r57b-dbg/lib" ]; then export VK="$HOME/drv-203/ps5vk-133r57b-dbg"; else export VK="$VK_REPO"; fi
fi
echo "build-m3b3c: driver $VK"

# 1. build the module (build-lsfg.sh -> /tmp/g6mod/lsfg/mod-native.elf)
bash "$HERE/setup.sh" > /dev/null
bash "$HERE/build-lsfg.sh" > /dev/null

# 2. embed the module as a raw binary object (symbols _binary_vk_bin_start/_end; relative path avoids the /tmp/ prefix)
cp /tmp/g6mod/lsfg/mod-native.elf "$HERE/vk.bin"
(cd "$HERE" && "$LLVM_BIN/ld.lld" -m elf_x86_64 -r -b binary -o vk_blob.o vk.bin)

# 2b. embed the player's Lossless.dll (written to /data/ps5-lsfg/ by the payload before loading the module)
cp "${LOSSLESS_DLL:-$HERE/../../Lossless.dll}" "$HERE/lossless.bin"  # your copy: the repo root, or LOSSLESS_DLL
(cd "$HERE" && "$LLVM_BIN/ld.lld" -m elf_x86_64 -r -b binary -o lossless_blob.o lossless.bin)

# 3. compile the loader + link the blobs
OUT=${OUT:-m3b3c.elf}
rm -f "$HERE/$OUT"
"$SDK/bin/prospero-clang" -Wall -Wextra -Werror -O2 -I"$HERE" -I"$M2" -I"$M2R" -o "$HERE/$OUT" "$HERE/m3b3c.c" "$HERE/vk_blob.o" "$HERE/lossless_blob.o" \
  2>&1 | grep -v 'no version information' || true
test -s "$HERE/$OUT" || { echo "BUILD FAILED: m3b3c"; exit 1; }
ls -la "$HERE/$OUT"
sha256sum "$HERE/$OUT"
