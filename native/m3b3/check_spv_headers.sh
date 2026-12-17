#!/bin/bash
# Check that the generated SPIR-V headers match the .comp sources in the tree. This is the same guard
# setup.sh applies before a build, without needing the PS5 SDK or a shader compiler, so CI can run it.
#   bash native/m3b3/check_spv_headers.sh          # check only
#   bash native/m3b3/check_spv_headers.sh --fix    # rebuild the stale ones (glslangValidator, spirv-opt, spirv-val)
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
sha() { (sha256sum 2>/dev/null || shasum -a 256) | cut -c1-16; }
fix=${1:-}
fail=0

check() { # <LABEL> <header> <generator command, from the repo root> <source>...
    local label=$1 header=$2 gen=$3
    shift 3
    local want have
    want=$(for f in "$@"; do tr -d '\r' < "$HERE/$f"; done | sha)
    have=$(sed -n "s/^#define ${label}_SRC_HASH \"\([0-9a-f]*\)\".*/\1/p" "$HERE/$header")
    if [ "$have" != "$want" ]; then
        if [ "$fix" = --fix ]; then
            echo "$header is stale: $gen" >&2
            (cd "$HERE/../.." && eval "$gen") || fail=1
        else
            echo "FAIL: $header is stale (built from ${have:-unknown}, the tree has $want): run $gen" >&2
            fail=1
        fi
    else
        echo "OK: $header ($want)"
    fi
}

check MVFG mvfg_spv.h "bash native/m3b3/gen_mvfg_spv_h.sh" mvfg.comp
# F4i: the same source for a 1920x1080 ring (setup.sh takes it in place of mvfg_spv.h when G6_FSR4_FG=1)
check MVFG mvfg_spv_f4i.h "MVFG_RW=1920 MVFG_RH=1080 MVFG_OUT=mvfg_spv_f4i.h bash native/m3b3/gen_mvfg_spv_h.sh" mvfg.comp
check MVVIEW mvview_spv.h "bash native/m3b3/gen_mvview_spv_h.sh" mvview.comp mvcalib.comp
FSR3_SRCS=(
    fsr3/of_luma.comp fsr3/of_downsample.comp fsr3/of_scd.comp fsr3/of_scd_finalize.comp
    fsr3/of_search.comp fsr3/of_filter.comp fsr3/of_scale.comp fsr3/of_warp.comp
    fsr3/fi_of_clear.comp fsr3/fi_of_scatter.comp fsr3/fi_of_resolve.comp
    fsr3/fi_mv_prep.comp fsr3/fi_mv_scatter_keys.comp fsr3/fi_mv_scatter_write.comp
    fsr3/fi_mv_down4.comp fsr3/fi_resolve.comp
)
check FSR3 fsr3_spv.h "bash native/m3b3/fsr3/gen_fsr3_spv_h.sh" "${FSR3_SRCS[@]}"
# F4s: the same sources for a 960x540 field (setup.sh takes it in place of fsr3_spv.h when G6_FSR4_FG=1)
check FSR3 fsr3_spv_f4s.h "FSR3_MW=960 FSR3_MH=540 FSR3_SRW=1920 FSR3_SRH=1080 FSR3_OUT=fsr3_spv_f4s.h bash native/m3b3/fsr3/gen_fsr3_spv_h.sh" \
    "${FSR3_SRCS[@]}"
check POST post_spv.h "bash native/m3b3/gen_post_spv_h.sh" post_rcas.comp
check FG_COPY fg_copy_spv.h "bash native/m3b3/gen_fg_copy_spv_h.sh" fg_copy.comp # F6g: the copy into P in its own pipeline
exit $fail
