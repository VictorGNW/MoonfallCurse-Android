#include "fast/renderer/shaderc_compiler.h"
#include <chrono>
#include <iostream>
#include <stdexcept>

using namespace Fast::Renderer;
int main() {
    const auto directory = std::filesystem::temp_directory_path() /
        ("triaevum-shaderc-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!std::filesystem::create_directory(directory)) return 1;
    int result = 0;
    try {
        const auto& contract = ShadercCompilerContract();
        if (contract.empty()) throw std::runtime_error("compiler identity unavailable");
        SpirvCache cache;
        cache.Configure(directory, contract, 4U * 1024U * 1024U);
        const std::string source = "#version 450\nlayout(location=0) out vec4 color; void main(){color=vec4(0.5);}";
        const auto compile = [&] { return CompileShadercSpirv(source, SpirvStage::Fragment, "cache-test.frag"); };
        const auto expected = compile();
        if (cache.Resolve(source, SpirvStage::Fragment, compile) != expected)
            throw std::runtime_error("cold compiler output changed");
        cache.Configure(directory, contract, 4U * 1024U * 1024U);
        const auto actual = cache.Resolve(source, SpirvStage::Fragment, []() -> std::vector<uint32_t> {
            throw std::runtime_error("warm cache unexpectedly compiled");
        });
        if (actual != expected || cache.Stats().Hits != 1 || cache.Stats().Compilations != 0)
            throw std::runtime_error("warm compiler output changed");
        if (cache.Resolve(source, SpirvStage::Fragment, compile) != expected ||
            cache.Stats().MemoryHits != 1 || cache.Stats().Hits != 1 || cache.Stats().Compilations != 0)
            throw std::runtime_error("resident compiler output changed or disk reread");
        // Use a synthetic source outside the embedded pass catalogue, so
        // the cold and warm paths really exercise shaderc and disk reuse.
        CachedPassShaderCompiler passes;
        const std::string fragment =
            "#version 450\nlayout(location=0) out vec4 c; void main(){c=vec4(float(GRASS_AUXILIARY_OUTPUTS));}";
        const auto variant = [&](const char* value) {
            return passes.Resolve(fragment, SpirvStage::Fragment, "macro.frag",
                                  {{"GRASS_AUXILIARY_OUTPUTS", value}});
        };
        passes.Configure(directory);
        const auto first = variant("0"), second = variant("1");
        if (first == second || passes.Stats().Compilations != 2 || passes.Stats().Writes != 2)
            throw std::runtime_error("macro variants shared bytecode");
        passes.Configure(directory);
        if (variant("1") != second || variant("0") != first ||
            passes.Stats().Compilations || passes.Stats().Hits != 2)
            throw std::runtime_error("pass cache lost macro variants");
        std::cout << "Real shaderc cold/warm parity: " << expected.size() << " words; " << contract << '\n';
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    std::filesystem::remove_all(directory);
    return result;
}
