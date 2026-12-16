#!/bin/bash
# Host test of the firmware profiles + the reghook against the original (git HEAD) reghook. Needs gcc or clang.
#   bash native/m2r/tests/run_hook_fw_test.sh [git-ref-of-the-original]   (default: the repo's first commit)
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
M2R="$(cd "$HERE/.." && pwd)"
REPO="$(git -C "$M2R" rev-parse --show-toplevel)"
REF=${1:-$(git -C "$REPO" rev-list --max-parents=0 HEAD | tail -1)}
# A shallow clone (git clone --depth 1, or actions/checkout's default) has no first commit: rev-list returns
# HEAD, so the "original" would be the current code and section 3 would compare it with itself. Refuse instead.
if [ "$(git -C "$REPO" rev-parse --is-shallow-repository)" = true ] && [ -z "${1:-}" ]; then
  echo "shallow clone: its first commit is not the repo's (run git fetch --unshallow, or name the original ref)" >&2
  exit 2
fi
SINGLE_COMMIT_DEF=""
if git -C "$REPO" show "$REF:native/m2r/reghook.c" 2>/dev/null | grep -q "expand_count"; then
  # FloridaPerf baseline already includes the multi-registration fix in REF: verify reghook_blob.h hash matches current sources.
  want=$(python3 -I -c 'import hashlib,sys; print(hashlib.sha256(b"".join(open(p,"rb").read().replace(b"\r",b"") for p in sys.argv[1:])).hexdigest()[:16])' \
    "$M2R/reghook.c" "$M2R/reg_shared.h")
  grep -q "REGHOOK_SRC_HASH \"$want\"" "$M2R/reghook_blob.h" || {
    echo "reghook_blob.h hash mismatch (expected $want)" >&2
    exit 2
  }
  SINGLE_COMMIT_DEF="-DSINGLE_COMMIT=1"
fi
CC=${CC:-cc}
X86_FLAGS="-mno-red-zone -mgeneral-regs-only"
if [ "$(uname -m)" = "arm64" ] || [ "$(uname -m)" = "aarch64" ]; then X86_FLAGS=""; fi
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
# sp() reads the movabs immediate the payload patches; on the host point it at the test's g_shared instead
seam() {
  python3 -I -c '
import platform, sys
s = open(sys.argv[1]).read()
old = "__asm__ volatile(\"movabsq $0x5a5a4d52425a5a5a, %0\" : \"=r\"(p)); /* REG_PLACEHOLDER */"
assert s.count(old) == 1, "sp() placeholder line not found in " + sys.argv[1]
s = s.replace(old, "extern struct reg_shared *g_shared; p = (uint64_t)(uintptr_t)g_shared;")
if platform.system() == "Darwin":
    s = s.replace("section(\".text.entry\"), ", "").replace("section(\".hook2text\"), ", "")
open(sys.argv[2], "w").write(s)' "$1" "$2"
}
git -C "$REPO" show "$REF:native/m2r/reghook.c" > "$B/reghook_orig.c"
seam "$B/reghook_orig.c" "$B/old.c"
seam "$M2R/reghook.c" "$B/new.c"
F="-O2 -fPIC -ffreestanding -fno-builtin -fno-stack-protector $X86_FLAGS -Wall -Wextra -Werror"
$CC $F -I"$M2R" -Dreg_entry=old_reg_entry -Dhook2=old_hook2 -c "$B/old.c" -o "$B/old.o"
$CC $F -I"$M2R" -Dreg_entry=new_reg_entry -Dhook2=new_hook2 -c "$B/new.c" -o "$B/new.o"
$CC -O1 -Wall -Wextra -Werror $SINGLE_COMMIT_DEF -I"$M2R" -o "$B/t" "$HERE/hook_fw_test.c" "$B/old.o" "$B/new.o"
echo "original reghook.c: $REF"
"$B/t"
