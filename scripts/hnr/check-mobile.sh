#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../runtime/three_ds_recomp"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
shader="${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME}/shader-tools/linux-x86_64"
cat >"$tmp/check.cpp" <<'CPP'
#include "fast/extension/pica_scanout_effects.h"
#include "bcn_dds.h"
#include <cassert>
#include <iostream>
#include <stdexcept>
int main(int argc, char**) {
    using namespace Fast::Extension;
    using Oot3d::Renderer::DecodeBcnDds;
    for (unsigned format : {71,72,74,75,77,78,80,83,98,99}) {
        // Three compressed blocks across two levels, with a partial right edge.
        std::vector<uint8_t> dds(148 + 3 * ((format <= 72 || format == 80) ? 8 : 16));
        auto write = [&](int at, unsigned value) {
            for (int i = 0; i < 4; ++i) dds[at+i] = uint8_t(value >> (8*i));
        };
        write(0,0x20534444); write(4,124); write(12,3); write(16,5); write(28,2);
        write(76,32); write(80,4); write(84,0x30315844); write(128,format);
        write(132,3); write(140,1);
        if (format >= 98) dds[148] = dds[164] = dds[180] = 64;
        auto image = DecodeBcnDds(dds);
        assert(image.BaseRgba8.size() == 60 && image.MipsRgba8.size() == 8);
        assert(image.Srgb == (format==72 || format==75 || format==78 || format==99));
        dds.pop_back();
        try { DecodeBcnDds(dds); return 1; } catch (const std::runtime_error&) {}
    }
    std::cout << BuildPicaScanoutFragmentShader(true, {}, PicaScanoutOrientation::Surface, argc > 1,
        argc < 3 ? std::nullopt : std::optional<bool>(argc == 4));
}
CPP
ext=src/fast/extension
"${CXX:-g++}" -std=c++20 -Iinclude -I"$ext" -ffunction-sections -Wl,--gc-sections "$tmp/check.cpp" \
    "$ext"/{bcn_dds,spatial_aa,pica_scanout_effects,toon_outline_shader,ambient_occlusion_composite,reflection_debug}.cpp -o "$tmp/check"
"$tmp/check" >"$tmp/base.frag"
"$tmp/check" sgsr >"$tmp/sgsr.frag"
grep -q sgsr_edge_direction "$tmp/sgsr.frag"
grep -q 'oot3d_fxaa(source_uv, center)' "$tmp/sgsr.frag"
grep -q 'oot3d_toon_outline_edge' "$tmp/base.frag"
if grep -q 'oot3d_toon_outline_edge' "$tmp/sgsr.frag"; then exit 1; fi
"$tmp/check" sgsr fixed >"$tmp/pure.frag"
"$tmp/check" sgsr fixed fxaa >"$tmp/combined.frag"
if grep -q 'oot3d_fxaa' "$tmp/pure.frag"; then exit 1; fi
grep -q 'center = oot3d_fxaa' "$tmp/combined.frag"
if grep -q 'scanout.aa_mode == 4u' "$tmp/combined.frag"; then exit 1; fi
for mode in base sgsr pure combined; do
    for target in vulkan1.1 vulkan1.2; do
        "$shader/glslc" --target-env="$target" "$tmp/$mode.frag" -o "$tmp/$mode.spv"
        "$shader/spirv-val" --target-env "$target" "$tmp/$mode.spv"
    done
done
"$shader/spirv-val" --target-env vulkan1.2 "$ext/third_party/bcn_layer/astc_encoder.spv"
fp32="$ext/third_party/bcn_layer/astc_encoder_fp32.spv"
"$shader/spirv-val" --target-env vulkan1.2 "$fp32"
"$shader/spirv-dis" "$fp32" -o "$tmp/astc-fp32.spvasm"
grep -q 'OpCapability Int8' "$tmp/astc-fp32.spvasm"
if grep 'OpCapability' "$tmp/astc-fp32.spvasm" | grep -vE 'OpCapability (Shader|Int8)$'; then exit 1; fi
echo 'Scanout, SGSR, BCn DDS and ASTC SPIR-V: ok'
