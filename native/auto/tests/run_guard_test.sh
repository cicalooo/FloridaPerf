#!/bin/bash
# Host test of the launcher's crash fallback (native/auto/guard.inc). Needs gcc or clang.
#   bash native/auto/tests/run_guard_test.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CC=${CC:-cc}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
"$CC" -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-format-extra-args -fsanitize=address,undefined -o "$B/guard_test" "$HERE/guard_test.c"
cd "$B" && ./guard_test
