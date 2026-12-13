#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace Fast::Renderer3ds {

// Fixed RGBA layers. This path never samples the feedback buffer, reads
// lighting operands or substitutes an approximation for a split RGB/A stage.
struct PicaDirectMaterial {
    struct Layer {
        uint8_t Stage, Operation, A, B, C;
    };
    std::array<Layer, 6> Layers{};
    uint8_t Count = 0, Textures = 0;
    bool VertexColor = false;

    static PicaDirectMaterial Decode(std::span<const uint32_t> regs, uint8_t colorTextures) {
        constexpr unsigned bases[] = {0xc0, 0xc8, 0xd0, 0xd8, 0xf0, 0xf8};
        PicaDirectMaterial result;
        if (regs.size() <= 0xfc) return {};
        for (uint8_t stage = 0; stage < 6; ++stage) {
            const auto base = bases[stage];
            const auto sources = regs[base], ops = regs[base + 2];
            const auto op = static_cast<uint8_t>(ops & 15U);
            if (regs[base + 1] || regs[base + 4] || ops != op * 0x10001U ||
                op == 6 || op == 7 || op > 9) return {};
            Layer layer{stage, op, 0, 0, 0};
            const unsigned arity = op == 0 ? 1 : op == 4 || op == 8 || op == 9 ? 3 : 2;
            uint8_t textures = 0;
            bool vertex = false, previous = false;
            for (unsigned i = 0; i < arity; ++i) {
                const auto operand = [&](uint32_t lane) {
                    const auto value = (lane >> (i * 4)) & 15U;
                    return stage == 0 && value == 15 ? (lane >> 8) & 15U : value;
                };
                const auto selector = operand(sources);
                if (selector != operand(sources >> 16)) return {};
                if (selector == 0) vertex = true;
                else if (selector >= 3 && selector <= 5) {
                    const uint8_t bit = 1U << (selector - 3);
                    if (!(colorTextures & bit)) return {};
                    textures |= bit;
                } else if (selector != 14 && !(stage && selector == 15)) return {};
                previous |= selector == 15;
                (i == 0 ? layer.A : i == 1 ? layer.B : layer.C) = static_cast<uint8_t>(selector);
            }
            // A previous-result replace at unit scale is idempotent after
            // the preceding byte rounding. No accepted layer reads feedback.
            if (!layer.Operation && layer.A == 15) continue;
            // With no combiner-buffer reads and both lanes overwritten,
            // the previous prefix contributes neither color nor samples.
            if (!previous) result = {};
            result.VertexColor |= vertex;
            result.Textures |= textures;
            result.Layers[result.Count++] = layer;
        }
        return result;
    }

    template<class Expression>
    std::string Emit(Expression expression) const {
        std::string code;
        for (unsigned slot = 0; slot < 3; ++slot) {
            if (Textures & (1U << slot))
                code += "    vec4 material_tex" + std::to_string(slot) + " = " +
                        expression(slot + 3, 0) + ";\n";
        }
        const auto input = [&](uint8_t selector, uint8_t stage) {
            if (selector >= 3 && selector <= 5)
                return "material_tex" + std::to_string(selector - 3);
            return expression(selector, stage);
        };
        for (unsigned i = 0; i < Count; ++i) {
            const auto& layer = Layers[i];
            const auto name = "material_layer" + std::to_string(i);
            const auto a = input(layer.A, layer.Stage);
            const auto b = layer.Operation ? input(layer.B, layer.Stage) : std::string{};
            const auto c = [&] { return input(layer.C, layer.Stage); };
            code += "    precise vec4 " + name + " = ";
            switch (layer.Operation) {
                case 0: code += a; break;
                case 1: code += a + " * " + b; break;
                case 2: code += a + " + " + b; break;
                case 3: code += a + " + " + b + " - vec4(0.5)"; break;
                case 4: code += "mix(" + b + ", " + a + ", " + c() + ")"; break;
                case 5: code += a + " - " + b; break;
                case 8: code += "fma(" + a + ", " + b + ", " + c() + ")"; break;
                case 9: code += "min(" + a + " + " + b + ", vec4(1.0)) * " + c(); break;
            }
            code += ";\n    combiner_output = vec4(byteround3(clamp(" + name +
                    ".rgb, vec3(0.0), vec3(1.0))), byteround1(clamp(" + name + ".a, 0.0, 1.0)));\n";
        }
        return code;
    }
};

} // namespace Fast::Renderer3ds
