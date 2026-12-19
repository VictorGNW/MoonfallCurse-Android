#include "fast/extension/vulkan_adapter_policy.h"

#include <iostream>
#include <stdexcept>

namespace {
void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    using namespace Fast::Extension;
    using Mode = VulkanPresentDispatchMode;
    try {
        VulkanAdapterCandidate candidate{
            0, "synthetic", VulkanAdapterClass::Integrated, 4096, true, true, true, true, true, 1, 0
        };
        Require(!IsVulkanAdapterSuitable(candidate), "Vulkan 1.0 must be rejected");
        candidate.ApiMinor = 1;
#ifdef __ANDROID__
        Require(IsVulkanAdapterSuitable(candidate), "Android legacy path must accept Vulkan 1.1");
#else
        Require(!IsVulkanAdapterSuitable(candidate), "Android compatibility must stay isolated");
#endif
#ifdef __ANDROID__
        for (const auto* name : { "Mali-G52 MC2", "Adreno (TM) 619", "Samsung Xclipse 540" }) {
            auto legacy = candidate;
            legacy.Name = name;
            legacy.EnumerationIndex = 7;
            legacy.Class = VulkanAdapterClass::Discrete;
            auto modern = candidate;
            modern.Name = "Mali-G615 MC2";
            modern.ApiMinor = 3;
            Require(SelectVulkanAdapter({ legacy, modern }).CandidatePosition == 1,
                    "modern renderer takes priority over legacy even with a lower class score");
            Require(SelectVulkanAdapter({ modern, legacy }, 7).CandidatePosition == 1,
                    "explicit legacy selection must use enumeration index");
            modern.HasSurfaceFormats = false;
            Require(SelectVulkanAdapter({ legacy, modern }).CandidatePosition == 0, "fallback to a viable 1.1 adapter");
            legacy.HasSwapchainExtension = false;
            Require(!SelectVulkanAdapter({ legacy, modern }, 7).CandidatePosition,
                    "explicit selection cannot bypass legacy presentation requirements");
            Require(!SelectVulkanAdapter({ legacy, modern }).CandidatePosition, "no device can present");
        }
#endif
        candidate.ApiMinor = 2;
        Require(IsVulkanAdapterSuitable(candidate), "Vulkan 1.2 must keep the modern path");
        for (auto field : { &VulkanAdapterCandidate::HasGraphicsQueue, &VulkanAdapterCandidate::HasPresentQueue,
                            &VulkanAdapterCandidate::HasSwapchainExtension, &VulkanAdapterCandidate::HasSurfaceFormats,
                            &VulkanAdapterCandidate::HasPresentModes }) {
            candidate.*field = false;
            Require(!IsVulkanAdapterSuitable(candidate), "presentation capability is mandatory");
            candidate.*field = true;
        }
        Require(ParseVulkanPresentDispatchMode("") == Mode::Automatic, "default parser");
        Require(ParseVulkanPresentDispatchMode("auto") == Mode::Automatic, "auto parser");
        Require(ParseVulkanPresentDispatchMode("async") == Mode::Asynchronous, "async parser");
        Require(ParseVulkanPresentDispatchMode("inline") == Mode::Inline, "inline parser");
        Require(ParseVulkanPresentDispatchMode("graphics") == Mode::GraphicsQueue, "graphics parser");
        bool rejected = false;
        try { (void)ParseVulkanPresentDispatchMode("unsupported"); }
        catch (const std::invalid_argument&) { rejected = true; }
        Require(rejected, "invalid mode must not silently change presentation");

        const auto automatic = ResolveVulkanQueueTopology(3, 3, 2);
        Require(automatic.AsynchronousPresent && automatic.PresentQueueIndex == 1 &&
                    automatic.RequestedGraphicsQueueCount == 2, "default behavior changed");
        const auto inlinePresent = ResolveVulkanQueueTopology(3, 3, 2, Mode::Inline);
        Require(!inlinePresent.AsynchronousPresent && inlinePresent.PresentQueueIndex == 1 &&
                    inlinePresent.RequestedGraphicsQueueCount == 2, "inline must only change dispatch");
        const auto graphics = ResolveVulkanQueueTopology(3, 3, 2, Mode::GraphicsQueue);
        Require(!graphics.AsynchronousPresent && graphics.PresentQueueIndex == 0 &&
                    graphics.RequestedGraphicsQueueCount == 1, "shared queue selection");

        const auto wayland = ResolveVulkanQueueTopology(3, 3, 2, Mode::Automatic, "wayland");
        Require(!wayland.AsynchronousPresent && wayland.RequestedGraphicsQueueCount == 1 &&
                    wayland.PresentQueueIndex == 0, "Wayland must default to the shared queue");
        // SDL2 reports its Android video driver as "Android" on the device.
        const auto android = ResolveVulkanQueueTopology(3, 3, 2, Mode::Automatic, "Android");
        Require(!android.AsynchronousPresent && android.RequestedGraphicsQueueCount == 1 &&
                    android.PresentQueueIndex == 0, "Android must default to the shared queue");
        const auto androidAsync = ResolveVulkanQueueTopology(3, 3, 2, Mode::Asynchronous, "Android");
        Require(androidAsync.AsynchronousPresent && androidAsync.PresentQueueIndex == 1,
                "Android must retain the explicit async override");
        for (const auto driver : {"x11", "windows", "cocoa", ""}) {
            const auto other = ResolveVulkanQueueTopology(3, 3, 2, Mode::Automatic, driver);
            Require(other.AsynchronousPresent && other.RequestedGraphicsQueueCount == 2,
                    "unrelated surface policy changed");
        }
        const auto waylandAsync = ResolveVulkanQueueTopology(3, 3, 2, Mode::Asynchronous, "wayland");
        Require(waylandAsync.AsynchronousPresent && waylandAsync.PresentQueueIndex == 1,
                "explicit diagnostic async override");
        const auto waylandInline = ResolveVulkanQueueTopology(3, 3, 2, Mode::Inline, "wayland");
        Require(!waylandInline.AsynchronousPresent && waylandInline.PresentQueueIndex == 1,
                "explicit diagnostic inline override");
        const auto waylandSeparate = ResolveVulkanQueueTopology(1, 4, 8, Mode::Automatic, "wayland");
        Require(!waylandSeparate.SharedFamily && !waylandSeparate.AsynchronousPresent &&
                    waylandSeparate.PresentFamily == 4 && !waylandSeparate.NriSwapchainEligible,
                "Wayland must retain a required separate present family");

        for (const auto mode : {Mode::Automatic, Mode::Asynchronous, Mode::Inline, Mode::GraphicsQueue}) {
            const auto single = ResolveVulkanQueueTopology(2, 2, 1, mode);
            Require(!single.AsynchronousPresent && single.PresentQueueIndex == 0 &&
                        single.RequestedGraphicsQueueCount == 1, "single queue device");
            const auto separate = ResolveVulkanQueueTopology(1, 4, 8, mode);
            Require(separate.GraphicsFamily == 1 && separate.PresentFamily == 4 &&
                        !separate.SharedFamily && !separate.NriSwapchainEligible &&
                        separate.RequestedGraphicsQueueCount == 1 && separate.PresentQueueIndex == 0,
                    "must preserve required separate presentation family");
            Require(separate.AsynchronousPresent == (mode == Mode::Automatic || mode == Mode::Asynchronous),
                    "separate family dispatch");
        }
        std::cout << "Vulkan presentation dispatch tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
