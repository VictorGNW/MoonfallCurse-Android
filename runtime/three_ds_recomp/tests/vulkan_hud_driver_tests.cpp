#include "fast/renderer3ds/vulkan_hud_driver.h"

#include "../src/fast/extension/android_vulkan_compatibility.h"

#include <cassert>
#include <cstring>

int main() {
    using Fast::Renderer3ds::VulkanHudDriver;
    VkPhysicalDeviceProperties device{};
    using namespace Fast::Extension;
#ifdef __ANDROID__
    constexpr bool android = true;
#else
    constexpr bool android = false;
#endif
    device.apiVersion = VK_API_VERSION_1_1;
    device.vendorID = 0x144D;
    std::strcpy(device.deviceName, "Samsung Xclipse 540");
    assert(UseXclipse540Compatibility(device) == android);
    assert(AvoidBarrierHeavyMobileEffects(device) == android);
    std::strcpy(device.deviceName, "Samsung Xclipse 940");
    assert(!AvoidBarrierHeavyMobileEffects(device));
    device.vendorID = 0x5143;
    std::strcpy(device.deviceName, "Adreno (TM) 610");
    assert(AvoidBarrierHeavyMobileEffects(device) == android);
    std::strcpy(device.deviceName, "Adreno (TM) 619");
    assert(!AvoidBarrierHeavyMobileEffects(device));
    device.vendorID = 0x13B5;
    std::strcpy(device.deviceName, "Mali-G52 MC2");
    assert(!AvoidBarrierHeavyMobileEffects(device));
    device = {};
    VkPhysicalDeviceDriverProperties driver{};
    assert(VulkanHudDriver(device, driver) == "Driver N/A");

    device.vendorID = 0x13B5;
    std::strcpy(device.deviceName, "Mali-G615 MC2");
    device.driverVersion = 0x0B001000;
    assert(VulkanHudDriver(device, driver) == "Mali r44p1"); // No driver properties on legacy Vulkan.
    driver.driverID = VK_DRIVER_ID_ARM_PROPRIETARY;
    std::strcpy(driver.driverName, "Mali-G615 MC2");
    assert(VulkanHudDriver(device, driver) == "Mali r44p1");
    device.driverVersion = VK_MAKE_VERSION(52, 0, 0);
    assert(VulkanHudDriver(device, driver) == "Mali r52p0");
    driver.driverID = VK_DRIVER_ID_MESA_PANVK;
    device.driverVersion = VK_MAKE_VERSION(26, 2, 1);
    assert(VulkanHudDriver(device, driver) == "PanVK 26.2.1");
    driver = {};
    std::strcpy(driver.driverName, "panfrost");
    assert(VulkanHudDriver(device, driver) == "PanVK 26.2.1");

    driver = {};
    device.vendorID = 0x5143;
    std::strcpy(device.deviceName, "Adreno (TM) 750");
    device.driverVersion = VK_MAKE_VERSION(512, 822, 0);
    assert(VulkanHudDriver(device, driver) == "Qualcomm v822");
    driver.driverID = VK_DRIVER_ID_QUALCOMM_PROPRIETARY;
    device.driverVersion = VK_MAKE_VERSION(512, 806, 12);
    assert(VulkanHudDriver(device, driver) == "Qualcomm v806.12");
    device.driverVersion = 0;
    assert(VulkanHudDriver(device, driver) == "Qualcomm");

    driver.driverID = VK_DRIVER_ID_MESA_TURNIP;
    assert(VulkanHudDriver(device, driver) == "Turnip");
    device.driverVersion = VK_MAKE_VERSION(26, 3, 0);
    assert(VulkanHudDriver(device, driver) == "Turnip 26.3.0");
    std::strcpy(driver.driverInfo, "Mesa 26.3.0-devel (git-1234567)");
    assert(VulkanHudDriver(device, driver) == "Turnip 26.3.0-devel");
    driver.driverID = VkDriverId(0);
    std::strcpy(driver.driverName, "turnip");
    assert(VulkanHudDriver(device, driver) == "Turnip 26.3.0-devel");

    driver = {};
    driver.driverID = VK_DRIVER_ID_SAMSUNG_PROPRIETARY;
    device.driverVersion = VK_MAKE_VERSION(3, 2, 5);
    assert(VulkanHudDriver(device, driver) == "Samsung 3.2.5");
    driver.driverID = VK_DRIVER_ID_IMAGINATION_PROPRIETARY;
    std::strcpy(driver.driverName, "PowerVR");
    assert(VulkanHudDriver(device, driver) == "PowerVR");
}
