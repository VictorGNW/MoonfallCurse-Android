#pragma once

#include "oot3d_native_pica_tev_expressions.h"
#include "fast/renderer3ds/pica_tev_program.h"

#include <array>
#include <cstdint>
#include <string>

namespace Oot3dNativeGame {

// Each output is an immutable RGB or alpha value. Resolve PREVIOUS and the
// delayed combiner buffer on the CPU, then emit only the final dependencies.
struct ComplexMaterial {
    struct Operand {
        uint8_t Source = 0, Modifier = 0;
        int Value = Zero;
        bool operator==(const Operand&) const = default;
    };
    struct ValueNode {
        std::array<Operand, 3> Inputs{};
        uint8_t Op = 0, Arity = 0, Scale = 1;
        bool DotAlpha = false;
        bool operator==(const ValueNode&) const = default;
    };

    static constexpr int Zero = -1, InitialBuffer = -2;
    std::array<ValueNode, 12> Nodes{};
    std::array<int, 2> Output{Zero, Zero};
    uint16_t Live = 0;
    // Bits 0..2 are physical samplers. Bit 3 is the procedural LUT input.
    uint8_t Textures = 0;
    bool VertexColor = false, SecondaryColor = false;

    static ComplexMaterial Build(const Fast::Renderer3ds::PicaTevProgram& program) {
        ComplexMaterial m;
        std::array<int, 2> buffer{Zero, Zero}, pending{InitialBuffer, InitialBuffer};
        for (unsigned stage = 0; stage < 6; ++stage) {
            const auto& w = program.Stages[stage];
            const auto previous = m.Output;
            for (unsigned lane = 0; lane < 2; ++lane) {
                const unsigned index = 2 * stage + lane;
                auto& node = m.Nodes[index];
                node.Op = (w[2] >> (lane * 16)) & 15U;
                const unsigned scale = (w[3] >> (lane * 16)) & 3U;
                node.Scale = scale == 3 ? 1 : 1U << scale;
                node.DotAlpha = lane && (w[2] & 15U) == 7;
                node.Arity = node.DotAlpha ? 0 : !node.Op ? 1 :
                    (node.Op == 4 || node.Op == 8 || node.Op == 9) ? 3 : 2;
                bool stageConstant = false;
                const auto sources = w[0] >> (lane * 16);
                for (unsigned i = 0; i < node.Arity; ++i) {
                    auto& in = node.Inputs[i];
                    in.Source = (sources >> (4 * i)) & 15U;
                    if (!stage && i < 2 && in.Source == 15) in.Source = (sources >> 8) & 15U;
                    in.Modifier = (w[1] >> (12 * lane + 4 * i)) & (lane ? 7U : 15U);
                    const bool alpha = lane ? in.Modifier < 2 : (in.Modifier & 14U) == 2;
                    if (in.Source == 15) in.Value = previous[alpha];
                    if (in.Source == 13) in.Value = buffer[alpha];
                    stageConstant |= in.Source == 14;
                    m.VertexColor |= in.Source == 0;
                    m.SecondaryColor |= in.Source == 2;
                }
                const auto& first = node.Inputs[0];
                const bool pass = !node.DotAlpha && !node.Op && !first.Modifier &&
                                  node.Scale == 1 && first.Source == 15;
                m.Output[lane] = pass ? previous[lane] : static_cast<int>(index);
                // Operands already name the exact previous/buffer versions.
                // Constants are stage-local and DOT3_RGBA needs this stage's
                // unscaled RGB, so neither may alias a different stage.
                if (!pass && !stageConstant && !node.DotAlpha && node.Op != 7) {
                    for (unsigned prior = lane; prior < index; prior += 2) {
                        if (node == m.Nodes[prior]) {
                            m.Output[lane] = static_cast<int>(prior);
                            break;
                        }
                    }
                }
            }
            // A stage's write is visible two stages later, including when
            // only one of the two lanes was written or the stage was a copy.
            buffer = pending;
            for (unsigned lane = 0; lane < 2; ++lane)
                if (stage < 4 && (program.Control[0] & (1U << (8 + 4 * lane + stage))))
                    pending[lane] = m.Output[lane];
        }
        const auto mark = [&](int value) {
            if (value >= 0) m.Live |= 1U << value;
        };
        mark(m.Output[0]);
        mark(m.Output[1]);
        for (int i = 11; i >= 0; --i) {
            if (!(m.Live & (1U << i))) continue;
            const auto& node = m.Nodes[i];
            if (node.DotAlpha) mark(i - 1);
            for (unsigned j = 0; j < node.Arity; ++j) {
                const auto& in = node.Inputs[j];
                mark(in.Value);
                if (in.Source >= 3 && in.Source <= 6) m.Textures |= 1U << (in.Source - 3);
            }
        }
        return m;
    }

    template<class Source>
    std::string Emit(Source source, bool& supported) const {
        using namespace TevExpressions;
        std::string code;
        for (unsigned i = 0; i < 4; ++i)
            if (Textures & (1U << i))
                code += "    vec4 material_tex" + std::to_string(i) + " = " + source(i + 3, 0) + ";\n";
        const auto name = [](int i) { return "material_value" + std::to_string(i); };
        for (unsigned i = 0; i < Nodes.size(); ++i) {
            if (!(Live & (1U << i))) continue;
            const auto& node = Nodes[i];
            const bool alpha = i & 1U;
            std::array<std::string, 3> args;
            for (unsigned j = 0; j < node.Arity; ++j) {
                const auto& in = node.Inputs[j];
                std::string v;
                if (in.Source == 13 || in.Source == 15) {
                    if (in.Value == Zero) v = "vec4(0.0)";
                    else if (in.Value == InitialBuffer) v = "next_combiner_buffer";
                    else if (in.Value & 1) v = "vec4(" + name(in.Value) + ")";
                    else v = "vec4(" + name(in.Value) + ", 0.0)";
                } else if (in.Source >= 3 && in.Source <= 6) {
                    v = "material_tex" + std::to_string(in.Source - 3);
                } else {
                    v = source(in.Source, i / 2);
                }
                args[j] = alpha ? AlphaModifier(v, in.Modifier, supported)
                                : ColorModifier(v, in.Modifier, supported);
            }
            // DOT3_RGBA copies the rounded red component before RGB scaling.
            const auto expression = node.DotAlpha ? name(i - 1) + "_raw.r" :
                alpha ? AlphaOperation(node.Op, args[0], args[1], args[2], supported)
                      : ColorOperation(node.Op, args[0], args[1], args[2], supported);
            const std::string type = alpha ? "float " : "vec3 ";
            const auto raw = name(i) + "_raw";
            code += "    precise " + type + raw + (alpha ? " = byteround1(clamp(" : " = byteround3(clamp(")
                  + expression + ", 0.0, 1.0));\n";
            code += "    precise " + type + name(i) + " = ";
            code += node.Scale == 1 ? raw : "clamp(" + raw + " * " + std::to_string(node.Scale) + ".0, 0.0, 1.0)";
            code += ";\n";
        }
        code += "    combiner_output = vec4(";
        code += Output[0] == Zero ? "vec3(0.0)" : name(Output[0]);
        code += ", ";
        code += Output[1] == Zero ? "0.0" : name(Output[1]);
        return code + ");\n";
    }
};
} // namespace Oot3dNativeGame
