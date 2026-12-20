// Isolated ARM64 tests only. The 0.5.2 shared library supplies the generated
// registry API. It is not linked into the new runtime's symbol lookup scope.
#include "oot3d_native_a32_registry.h"
#include "oot3d_native_true_aot_blocks.h"
#include "titles/mm3d/dekui/core_test_sites.h"
#include "titles/mm3d/adapter/mm3d_lighting_hook_sites.h"

#include <cstdio>
#include <dlfcn.h>
#include <filesystem>

namespace Oot3dNativeGame {
namespace {
struct Provider {
    decltype(&Oot3dNativeA32Registry) registry{};
    decltype(&ConfigureOot3dNativeA32Candidates) configure{};
    decltype(&Oot3dTrueAotBlockEntryPoints) entries{};
    decltype(&ResetOot3dTrueAotBlockStats) reset{};
    decltype(&GetOot3dTrueAotBlockStats) stats{};
    decltype(&ExecuteOot3dTrueAotBlock) execute{};
};

template<class T>
bool Resolve(void* handle, T& fn, const char* name) {
    auto* address = dlsym(handle, name);
    Dl_info info{};
    if (!address || !dladdr(address, &info) || !info.dli_fname ||
        std::filesystem::path(info.dli_fname).filename() != "libmm3d_registry_052.so") {
        std::fprintf(stderr, "MM3D A32: invalid provider for %s\n", name);
        return false;
    }
    fn = reinterpret_cast<T>(address);
    return true;
}

Provider OpenProvider() {
    Dl_info info{};
    if (!dladdr(reinterpret_cast<void*>(&OpenProvider), &info) || !info.dli_fname)
        return {};
    const auto dir = std::filesystem::path(info.dli_fname).parent_path();
    if (!dir.is_absolute()) return {};
    // Absolute path and local scope are important: the provider keeps its
    // original SONAME. Keep it loaded for the lifetime of the registry.
    void* handle = dlopen((dir / "libmm3d_registry_052.so").c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        std::fprintf(stderr, "MM3D A32 provider: %s\n", dlerror());
        return {};
    }
    Provider api;
    if (!Resolve(handle, api.registry, "_ZN15Oot3dNativeGame22Oot3dNativeA32RegistryEv") ||
        !Resolve(handle, api.configure, "_ZN15Oot3dNativeGame33ConfigureOot3dNativeA32CandidatesENSt6__ndk14spanIKjLm18446744073709551615EEE") ||
        !Resolve(handle, api.entries, "_ZN15Oot3dNativeGame28Oot3dTrueAotBlockEntryPointsEv") ||
        !Resolve(handle, api.reset, "_ZN15Oot3dNativeGame27ResetOot3dTrueAotBlockStatsEv") ||
        !Resolve(handle, api.stats, "_ZN15Oot3dNativeGame25GetOot3dTrueAotBlockStatsEv") ||
        !Resolve(handle, api.execute, "_ZN15Oot3dNativeGame24ExecuteOot3dTrueAotBlockEjRN5oot3d6recomp3a3210GuestStateERNS2_9MemoryBusEPNS2_15ExecutionResultEPv"))
        return {};

    // Apply rule D8 to the live registry, before its first use.
    const auto& registry = api.registry();
    for (const auto& site : Mm3dDekui::TestData::Sites) {
        if (!FindBlock(registry, site.pc) || !FindBlock(registry, site.pc + 4U)) {
            std::fprintf(stderr, "MM3D A32: missing boundary at %08x or continuation\n", site.pc);
            return {};
        }
    }
    for (const auto& site : kMm3dLightingHookSites) {
        if (!FindBlock(registry, site.Pc)) {
            std::fprintf(stderr, "MM3D A32: missing lighting block %08x\n", site.Pc);
            return {};
        }
    }
    std::fprintf(stderr, "MM3D A32 0.5.2: verified %zu patch pairs and %zu lighting sites\n",
                 Mm3dDekui::TestData::Sites.size(), kMm3dLightingHookSites.size());
    return api;
}

const Provider& GetProvider() {
    static const auto api = OpenProvider();
    return api;
}
} // namespace

bool Mm3dRegistryProviderReady() noexcept { return GetProvider().registry != nullptr; }

const oot3d::recomp::a32::Registry& Oot3dNativeA32Registry() noexcept {
    static constexpr oot3d::recomp::a32::Registry empty{};
    return GetProvider().registry ? GetProvider().registry() : empty;
}

void ConfigureOot3dNativeA32Candidates(std::span<const uint32_t> points) noexcept {
    if (auto fn = GetProvider().configure) fn(points);
}

std::span<const uint32_t> Oot3dTrueAotBlockEntryPoints() noexcept {
    return GetProvider().entries ? GetProvider().entries() : std::span<const uint32_t>{};
}

void ResetOot3dTrueAotBlockStats() noexcept {
    if (auto fn = GetProvider().reset) fn();
}

Oot3dTrueAotBlockStats GetOot3dTrueAotBlockStats() noexcept {
    return GetProvider().stats ? GetProvider().stats() : Oot3dTrueAotBlockStats{};
}

bool ExecuteOot3dTrueAotBlock(uint32_t pc, oot3d::recomp::a32::GuestState& state,
                              oot3d::recomp::a32::MemoryBus& memory,
                              oot3d::recomp::a32::ExecutionResult* result, void* user) {
    const auto fn = GetProvider().execute;
    return fn && fn(pc, state, memory, result, user);
}
} // namespace Oot3dNativeGame
