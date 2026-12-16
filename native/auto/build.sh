#!/bin/bash
# Build payloads/floridaperf.elf: the resident always-listening launcher (ps5fg_auto.c) with the inner payload
# (payloads/floridaperf-oneshot.elf) embedded for continuous re-arming across game closes and reopens.
#   PAYLOAD=<elf>  the inner payload to embed (default: payloads/floridaperf-oneshot.elf)
#   OUT=<name>     output filename in payloads/ (default: floridaperf.elf)
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DST="$(cd "$HERE/../.." && pwd)/payloads"
mkdir -p "$DST"

REPO_TC="$HERE/../../toolchain"
if [ -z "${PS5_PAYLOAD_SDK:-}" ] && [ ! -d "$HOME/rps5/toolchain/ps5-payload-sdk" ] && [ -d "$REPO_TC/ps5-payload-sdk" ]; then
  PS5_PAYLOAD_SDK="$(cd "$REPO_TC/ps5-payload-sdk" && pwd)"
fi
if [ -z "${LLVM_BIN:-}" ] && [ ! -d "$HOME/rps5/toolchain/LLVM-22.1.8-Linux-X64/bin" ]; then
  LLVM_BIN="$(dirname "$(command -v ld.lld)")"
fi
SDK=${PS5_PAYLOAD_SDK:-$HOME/rps5/toolchain/ps5-payload-sdk}
LLVM_BIN=${LLVM_BIN:-$HOME/rps5/toolchain/LLVM-22.1.8-Linux-X64/bin}
export PATH=$LLVM_BIN:$PATH
export LLVM_CONFIG=$LLVM_BIN/llvm-config
[ -d "$HOME/rps5/shimlib" ] && export LD_LIBRARY_PATH=$HOME/rps5/shimlib:${LD_LIBRARY_PATH:-}

PAYLOAD=${PAYLOAD:-$DST/floridaperf-oneshot.elf}
test -s "$PAYLOAD" || { echo "no payload at $PAYLOAD: build native/one first"; exit 1; }
OUT=${OUT:-floridaperf.elf}
OUT_PATH="$DST/$OUT"

# .incbin takes the path inside a string literal: use a copy at a path without spaces
B=/tmp/ps5-fg-auto; mkdir -p "$B"; cp "$PAYLOAD" "$B/payload.elf"
rm -f "$OUT_PATH"
if ! clog=$("$SDK/bin/prospero-clang" -Wall -Wextra -Werror -O2 -DPAYLOAD_ELF="\"$B/payload.elf\"" \
    -o "$OUT_PATH" "$HERE/ps5fg_auto.c" 2>&1); then
  printf '%s\n' "$clog" >&2
  exit 1
fi
[ -n "$clog" ] && { printf '%s\n' "$clog" | grep -v 'no version information' || true; }
test -s "$OUT_PATH" || { echo "BUILD FAILED: $OUT_PATH"; exit 1; }
sha256_short() { (sha256sum "$1" 2>/dev/null || shasum -a 256 "$1") | cut -c1-8; }
file_size() { stat -c %s "$1" 2>/dev/null || stat -f %z "$1"; }
echo "$OUT $(sha256_short "$OUT_PATH") ($(file_size "$OUT_PATH") bytes); payload $(basename "$PAYLOAD") $(sha256_short "$PAYLOAD")"
