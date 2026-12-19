#pragma once

#include <vulkan/vulkan_core.h>

#include <string>
#include <string_view>

namespace Fast::Renderer3ds {

// Display only. The selected physical device tells us which driver actually loaded,
// including when a custom driver failed and the loader fell back to the system.
inline std::string VulkanHudDriver(const VkPhysicalDeviceProperties& device,
                                   const VkPhysicalDeviceDriverProperties& driver) {
    const uint32_t version = device.driverVersion;
    const auto major = VK_VERSION_MAJOR(version);
    const auto minor = VK_VERSION_MINOR(version);
    const auto patch = VK_VERSION_PATCH(version);
    const std::string_view name(driver.driverName);
    const std::string_view info(driver.driverInfo);
    auto id = driver.driverID;
    if (!id) {
        // Vulkan 1.1 can lack VK_KHR_driver_properties. Never override a reported driver.
        if (name == "turnip" || name == "Turnip")
            id = VK_DRIVER_ID_MESA_TURNIP;
        else if (name == "panfrost" || name == "Panfrost" || name == "panvk" || name == "PanVK")
            id = VK_DRIVER_ID_MESA_PANVK;
        else if (name.empty() && info.empty()) {
            if (device.vendorID == 0x5143 && major == 512)
                id = VK_DRIVER_ID_QUALCOMM_PROPRIETARY;
            else if (device.vendorID == 0x13B5 && std::string_view(device.deviceName).starts_with("Mali"))
                id = VK_DRIVER_ID_ARM_PROPRIETARY;
        }
    }

    const auto dottedVersion = [&]() -> std::string {
        if (!version)
            return {};
        return " " + std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
    };
    switch (id) {
        case VK_DRIVER_ID_ARM_PROPRIETARY:
            if (!major)
                return "Mali";
            return "Mali r" + std::to_string(major) + "p" + std::to_string(minor) +
                   (patch ? "." + std::to_string(patch) : "");
        case VK_DRIVER_ID_QUALCOMM_PROPRIETARY:
            // Modern Adreno versions are 512.<release>.<revision>. Older encodings are opaque.
            if (major != 512 || !minor)
                return "Qualcomm";
            return "Qualcomm v" + std::to_string(minor) + (patch ? "." + std::to_string(patch) : "");
        case VK_DRIVER_ID_SAMSUNG_PROPRIETARY:
            return "Samsung" + dottedVersion();
        case VK_DRIVER_ID_MESA_TURNIP:
        case VK_DRIVER_ID_MESA_PANVK: {
            const std::string label = id == VK_DRIVER_ID_MESA_TURNIP ? "Turnip" : "PanVK";
            constexpr std::string_view prefix = "Mesa ";
            if (info.starts_with(prefix)) {
                // Preserve e.g. -devel, but omit Git hashes and build details.
                const auto release = info.substr(prefix.size());
                if (!release.empty() && release.front() >= '0' && release.front() <= '9')
                    return label + " " + std::string(release.substr(0, release.find_first_of(" \t\r\n(")));
            }
            return label + dottedVersion();
        }
        default:
            return name.empty() ? "Driver N/A" : std::string(name);
    }
}

} // namespace Fast::Renderer3ds
