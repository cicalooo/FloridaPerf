#!/bin/bash
# Build the FloridaPerf payload (Base PS5 · 120 Hz HDR · no Lossless.dll).
# Outputs go to <repo>/payloads/floridaperf.elf (or -tester.elf / -diag.elf).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DST="$(cd "$HERE/../.." && pwd)/payloads"
mkdir -p "$DST"

REPO_TC="$HERE/../../toolchain"
if [ -z "${PS5_PAYLOAD_SDK:-}" ] && [ ! -d "$HOME/rps5/toolchain/ps5-payload-sdk" ] && [ -d "$REPO_TC/ps5-payload-sdk" ]; then
  PS5_PAYLOAD_SDK="$(cd "$REPO_TC/ps5-payload-sdk" && pwd)"
fi
if [ "$(uname -s)" = "Darwin" ] && command -v brew >/dev/null 2>&1; then
  LLVM_P="$(brew --prefix llvm 2>/dev/null || true)"
  LLD_P="$(brew --prefix lld 2>/dev/null || true)"
  [ -d "$LLVM_P/bin" ] && export PATH="$LLVM_P/bin:$PATH"
  [ -d "$LLD_P/bin" ] && export PATH="$LLD_P/bin:$PATH"
fi
if [ -z "${LLVM_BIN:-}" ] && [ ! -d "$HOME/rps5/toolchain/LLVM-22.1.8-Linux-X64/bin" ]; then
  LLVM_BIN="$(dirname "$(command -v llvm-nm)")"
fi
SDK=${PS5_PAYLOAD_SDK:-$HOME/rps5/toolchain/ps5-payload-sdk}
LLVM_BIN=${LLVM_BIN:-$HOME/rps5/toolchain/LLVM-22.1.8-Linux-X64/bin}
LLD_BIN=${LLD_BIN:-$(command -v ld.lld || echo "$LLVM_BIN/ld.lld")}
export PATH=$LLVM_BIN:$PATH
export LLVM_CONFIG=$LLVM_BIN/llvm-config
[ -d "$HOME/rps5/shimlib" ] && export LD_LIBRARY_PATH=$HOME/rps5/shimlib:${LD_LIBRARY_PATH:-}

file_size() { stat -c %s "$1" 2>/dev/null || stat -f %z "$1"; }
sha256_short() { (sha256sum "$1" 2>/dev/null || shasum -a 256 "$1") | cut -c1-8; }

M3="$(cd "$HERE/../m3b3" && pwd)"
M2="$(cd "$HERE/../m3b2" && pwd)"
M2R="$(cd "$HERE/../m2r" && pwd)"
TESTER=${TESTER:-0}
DIAG=${DIAG:-0}
OUT=${ONE_OUT:-floridaperf.elf}

if [ -n "${MODULE_FROM:-}" ]; then
  mkdir -p "$M3"
  python3 - "$MODULE_FROM" "$M3/vk.bin" "$LLVM_BIN/llvm-nm" <<'PY'
import hashlib, struct, subprocess, sys
elf, out, nm = sys.argv[1:4]
sym = {}
for l in subprocess.run([nm, elf], capture_output=True, text=True, check=True).stdout.splitlines():
    f = l.split()
    if len(f) == 3:
        sym[f[2]] = int(f[0], 16)
s, e = sym["_binary_vk_bin_start"], sym["_binary_vk_bin_end"]
b = open(elf, "rb").read()
phoff, = struct.unpack_from("<Q", b, 0x20)
phnum, = struct.unpack_from("<H", b, 0x38)
for i in range(phnum):
    t, _, off, va, _, fs, _, _ = struct.unpack_from("<IIQQQQQQ", b, phoff + i * 56)
    if t == 1 and va <= s and e <= va + fs:
        blob = b[off + s - va: off + e - va]
        open(out, "wb").write(blob)
        print("module from %s: %d bytes, sha256 %s" % (elf.rsplit("/", 1)[-1], len(blob), hashlib.sha256(blob).hexdigest()[:8]))
        break
else:
    sys.exit("the module blob is not in a file-backed segment of " + elf)
PY
  (cd "$M3" && "$LLD_BIN" -m elf_x86_64 -r -b binary -o vk_blob.o vk.bin)
fi

grep -aq -e 'mvfg: descriptor sets' -e 'F4 (FSR4 fork)' "$M3/vk.bin" || {
  echo "m3b3/vk.bin is not a FloridaPerf module: run the module build first"; exit 1;
}
[ -f "$M3/vk_blob.o" ] && [ ! "$M3/vk.bin" -nt "$M3/vk_blob.o" ] || {
  echo "vk_blob.o is older than vk.bin: rebuild m3b3"; exit 1;
}
VKBIN="$M3/vk.bin"
VKO="$M3/vk_blob.o"
DEFS="-DM3B3C_SF_POOL_BYTES=${SF_POOL_BYTES:-0}ULL -DM3B3C_EMBED_DLL=0 -DONE_NO_LSFG=1"

want=$(python3 -I -c 'import hashlib,sys; print(hashlib.sha256(b"".join(open(p,"rb").read().replace(b"\r",b"") for p in sys.argv[1:])).hexdigest()[:16])' \
  "$M2R/reghook.c" "$M2R/reg_shared.h")
grep -q "REGHOOK_SRC_HASH \"$want\"" "$M2R/reghook_blob.h" || {
  echo "m2r/reghook_blob.h is stale: run native/m2r/build.sh first"; exit 1;
}

if [ "$TESTER" = 1 ]; then
  OUT="${OUT%.elf}-tester.elf"
  DEFS="$DEFS -DONE_TESTER=1"
  T="$HERE/tester-obj"
  mkdir -p "$T"
  python3 "$HERE/scrub.py" "$VKBIN" "$T/vk.bin" "$(whoami)"
  (cd "$T" && "$LLD_BIN" -m elf_x86_64 -r -b binary -o vk_blob.o vk.bin)
  VKBIN="$T/vk.bin"
  VKO="$T/vk_blob.o"
fi
if [ "$DIAG" = 1 ]; then
  OUT="${OUT%.elf}-diag.elf"
  DEFS="$DEFS -DONE_DIAG=1"
fi
if [ "${CONTROL:-0}" = 1 ]; then
  OUT="${OUT%.elf}-control.elf"
  DEFS="$DEFS -DONE_CONTROL=1 -DNBUF=0 -DNO_LATE_ALLOC=1"
fi

rm -f "$DST/$OUT"
"$SDK/bin/prospero-clang" -Wall -Wextra -Werror -O2 $DEFS -I"$M2R" -I"$M3" -I"$M2" -o "$DST/$OUT" \
  "$HERE/ps5fg.c" "$HERE/part_m2inj.c" "$HERE/part_m3b3c.c" "$VKO" \
  2>&1 | grep -v 'no version information' || true
test -s "$DST/$OUT" || { echo "BUILD FAILED: $OUT"; exit 1; }
if grep -aqF 'This program cannot be run in DOS mode' "$DST/$OUT"; then
  echo "FAIL: a Windows PE image is inside $OUT - refused"; rm -f "$DST/$OUT"; exit 1
fi
if [ "$TESTER" = 1 ]; then
  python3 "$HERE/scrub.py" --check "$DST/$OUT" "$(whoami)" || { rm -f "$DST/$OUT"; exit 1; }
fi
echo "$OUT $(sha256_short "$DST/$OUT") ($(file_size "$DST/$OUT") bytes); module $(sha256_short "$VKBIN")"
