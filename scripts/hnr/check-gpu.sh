#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../runtime/three_ds_recomp"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
flags=(-std=c++20 -Iinclude -Wall -Wextra -Werror -UNDEBUG -D_GLIBCXX_ASSERTIONS
       -fsanitize=undefined -fsanitize-undefined-trap-on-error)
"${CXX:-g++}" "${flags[@]}" tests/mobile_gpu_checks.cpp src/fast/extension/gpu_profile_plan.cpp \
    src/fast/renderer3ds/pica_preparation_queue.cpp -pthread -o "$tmp/check"
"$tmp/check"
"${CXX:-g++}" "${flags[@]}" tests/gpu_copy_image_pool_tests.cpp -o "$tmp/pool"
"$tmp/pool"
"${CXX:-g++}" "${flags[@]}" ${VULKAN_INCLUDE:+-I"$VULKAN_INCLUDE"} \
    tests/vulkan_frame_descriptors_tests.cpp -o "$tmp/descriptors"
"$tmp/descriptors"
"${CXX:-g++}" "${flags[@]}" -std=c++17 ${VULKAN_INCLUDE:+-I"$VULKAN_INCLUDE"} \
    tests/panvk_target_tests.cpp -o "$tmp/targets"
"$tmp/targets"

# Compile the same selection policy for both platform contracts, without a driver.
for platform in desktop android; do
    defines=()
    if [[ $platform == android ]]; then defines+=(-D__ANDROID__); fi
    "${CXX:-g++}" "${flags[@]}" "${defines[@]}" tests/vulkan_present_dispatch_tests.cpp \
        src/fast/extension/vulkan_adapter_policy.cpp -o "$tmp/present-$platform"
    "$tmp/present-$platform"
    "${CXX:-g++}" "${flags[@]}" "${defines[@]}" ${VULKAN_INCLUDE:+-I"$VULKAN_INCLUDE"} \
        tests/vulkan_hud_driver_tests.cpp -o "$tmp/hud-$platform"
    "$tmp/hud-$platform"
done
