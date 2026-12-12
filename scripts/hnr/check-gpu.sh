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
