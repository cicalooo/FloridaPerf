#!/bin/bash
# The host test of f5_pick.h: Frame gen's memory layout beside FSR4 (F4z2's rule to the byte, and FSR4 not picked at
# launch), the generated frames a real one carries, and copy first.
#   bash native/m3b3/fsr4/tests/run_f5_test.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CXX=${CXX:-g++}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
"$CXX" -std=c++20 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -o "$B/f5_pick_test" "$HERE/f5_pick_test.cpp"
"$B/f5_pick_test"
