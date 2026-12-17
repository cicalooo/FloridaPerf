#!/bin/bash
# The generated frame against the truth on synthetic scenes (fi_quality_test.py), with the live shader sources at the
# sizes the FSR4 build uses (a 960x540 vector field). Run it after every change to fi_resolve.comp / fi_mv_*.comp.
# Needs glslangValidator, g++, the Vulkan loader with any driver (a GPU, or lavapipe), and numpy (or uv). About 2 minutes.
#   bash native/tools/replay/run_fi_quality_test.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
M3="$HERE/../../m3b3"
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
F="-DFSR3_MW=960 -DFSR3_MH=540"
glsl() { glslangValidator -V --target-env vulkan1.1 "$@" > "$B/log" || { cat "$B/log"; exit 1; }; }
for s in fi_mv_prep fi_mv_scatter_keys fi_mv_scatter_write fi_mv_down4; do glsl $F -o "$B/$s.spv" "$M3/fsr3/$s.comp"; done
glsl $F -DHW_HDR=0 -o "$B/fi_resolve_sw.spv" "$M3/fsr3/fi_resolve.comp"
glsl $F -DHW_HDR=1 -o "$B/fi_resolve_hw.spv" "$M3/fsr3/fi_resolve.comp"
glsl -DPASS=5 -DMVFG_RW=1920u -DMVFG_RH=1080u -o "$B/mvfg5.spv" "$M3/mvfg.comp"
g++ -O2 -std=c++17 $F -o "$B/replay" "$HERE/replay.cpp" -lvulkan
PY=(python3)
python3 -c 'import numpy' 2>/dev/null || PY=(uv run -q --no-project --with numpy python)
"${PY[@]}" "$HERE/fi_quality_test.py" "$B/replay" "$B" "$B/work" --check
