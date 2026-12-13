#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../runtime/three_ds_recomp"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sources=(tests/mobile_memory_checks.cpp src/fast/extension/{pica_geometry_registry,pica_nri_vertex_input,pica_nri_texture_upload}.cpp
         src/fast/renderer3ds/{pica_nri_upload,vulkan_pipeline_cache_store}.cpp src/fast/renderer/cache_file.cpp)
flags=(-std=c++20 -Iinclude -Wall -Wextra -Werror -UNDEBUG)
if [[ ${1:-} == --android ]]; then
    compiler="${ANDROID_NDK_HOME:?}/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android29-clang++"
    decoder=src/fast/extension/pica_texture_decode.cpp
    "$compiler" "${flags[@]}" -O2 -DTRIAEVUM_SCALAR_DECODE -DDecodePicaTextureRgba8=DecodeScalar \
        -c "$decoder" -o "$tmp/reference.o"
    "$compiler" "${flags[@]}" -O2 -DTEST_COLOR_TILES -static-libstdc++ "${sources[@]}" \
        "$decoder" src/fast/renderer3ds/pica_preparation_queue.cpp "$tmp/reference.o" -o "$tmp/check"
    remote=$(adb shell mktemp -d /data/local/tmp/mc-uma.XXXXXX | tr -d '\r')
    [[ $remote == /data/local/tmp/mc-uma.?????? ]]
    trap 'adb shell "rm -f $remote/check $remote/cache; rmdir $remote"; rm -rf "$tmp"' EXIT
    adb push "$tmp/check" "$remote/check"
    adb shell "chmod 700 $remote/check && $remote/check $remote/cache"
else
    "${CXX:-g++}" "${flags[@]}" ${VULKAN_INCLUDE:+-I"$VULKAN_INCLUDE"} \
        -D_GLIBCXX_ASSERTIONS -fsanitize=undefined -fsanitize-undefined-trap-on-error "${sources[@]}" -o "$tmp/check"
    "$tmp/check" "$tmp/cache"
fi
