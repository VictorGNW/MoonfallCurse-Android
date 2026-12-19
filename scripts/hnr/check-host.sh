#!/usr/bin/env bash
# Linux host tests. No ROM, Android SDK, Vulkan device or gameplay.
set -euo pipefail
cd "$(dirname "$0")/../../tools/oot3d/native_game_runtime"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cxx=( "${CXX:-g++}" -std=c++20 -I. -I../native_pica_frontend
      -I../../../runtime/three_ds_recomp/include -I../../triaevum_release/vendor/include
      -I../../../titles/oot3d/{topscreen,environment,gameplay}
      -ffunction-sections -fdata-sections )
# Exercise Android timing logic against the host clock, without starting SDL.
"${cxx[@]}" -D__ANDROID__ oot3d_native_presentation_pacer.cpp \
    ../../renderer/tev_program/presentation_pacer_tests.cpp -o "$tmp/pacer"
"$tmp/pacer" 2>"$tmp/pacer.log"
grep -q 'TRIAEVUM_PACING target_ms=16.67 .*within_2ms=120/120 .*window_spin_ms=0.000 window_sleep_ms=0.000 short_spins=0' "$tmp/pacer.log"
echo 'Pacer deadline recovery, wake margin and cap reset: ok'
# Link only the frame policy and the test memory bus. No title or SDL host.
"${cxx[@]}" -I../typed_gameplay -I../native_a32_runtime/upstream -I../native_a32_runtime/upstream/recomp \
    oot3d_native_frame_rate{,_tests}.cpp oot3d_native_presentation_pacer.cpp \
    oot3d_native_a32_memory_bus_defaults.cpp ../typed_gameplay/oot3d_gameplay_time.cpp \
    -Wl,--gc-sections -x c++ - -o "$tmp/frame-rate" <<'CPP'
void RunNativeFrameRateTests();
int main() { RunNativeFrameRateTests(); }
CPP
"$tmp/frame-rate"
echo 'Frame rate, interpolation recovery and bounded retry delay: ok'
"${cxx[@]}" -Wall -Wextra -Werror hybrid/hnr_tests.cpp -o "$tmp/unit"
"$tmp/unit" 2>"$tmp/negative.log" || { cat "$tmp/negative.log"; exit 1; }
grep -q 'expected=1 draws=2 mismatches=2' "$tmp/negative.log"
echo 'HNR contract and negative shadow cases: ok'
# Compare the actual visual scheduler against the reference on synthetic draws.
"${cxx[@]}" -O1 -Wl,--gc-sections -pthread oot3d_native_pica_visual_frame{,_equivalence_tests}.cpp -o "$tmp/visual"
"$tmp/visual" --workers
TRIAEVUM_VISUAL_WORKERS=2 "$tmp/visual" 0
# Same pack as triaevum_add_spirv_pack on toolchains without #embed.
python3 - "$tmp" <<'PY'
from pathlib import Path
import sys
pack = Path('../native_pica_frontend/oot3d_native_vertex.spvpack')
(Path(sys.argv[1]) / (pack.name + '.inc')).write_text(','.join(map(str, pack.read_bytes())))
PY
compile() {
    "${cxx[@]}" -DTRIAEVUM_SPIRV_PACK_EMBED=0 -I"$tmp" "${@:2}" -c "$1" -o "$tmp/$(basename "$1" .cpp).o"
}
for src in oot3d_native_pica_{vulkan_bridge_tests,vulkan_plan,visual_frame}.cpp ../native_pica_frontend/oot3d_native_vertex_binaries.cpp; do
    compile "$src"
done
for mode in off on; do
    flags=()
    if [[ $mode == on ]]; then flags+=(-DTRIAEVUM_HNR_SHADOW=1); fi
    for src in oot3d_native_pica_{vulkan_bridge,presentation_scheduler}.cpp; do
        compile "$src" "${flags[@]}"
    done
    "${cxx[@]}" -Wl,--gc-sections "$tmp"/*.o -o "$tmp/bridge"
    "$tmp/bridge" 2>"$tmp/$mode.log" || { cat "$tmp/$mode.log"; exit 1; }
done
if grep -q TRIAEVUM_HNR_SHADOW "$tmp/off.log"; then exit 1; fi
grep -q "host=42 .*candidates=1 first_pc=00000009 first_pipeline=0000000000000005 .*simple=1 simple_pc=00000009 simple_pipeline=0000000000000005" "$tmp/on.log"
grep -q 'materialize=1' "$tmp/on.log"
grep -q 'kind=1 .*materialize=0' "$tmp/on.log"
python3 ../../../scripts/hnr/summarize.py "$tmp/on.log"
