#include <adrenotools/driver.h>
#include <android/log.h>
#include <dlfcn.h>
#include <jni.h>
#include <unistd.h>

#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>
#include "fast/renderer3ds/pica_vulkan_targets.h"

#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace {
std::mutex loaderMutex;
void* loaderHandle = nullptr;
VkDriverId selectedDriver{};

template <typename Function>
Function VulkanEntry(const char* name) {
    std::lock_guard lock(loaderMutex);
    if (!loaderHandle)
        loaderHandle = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    auto entry = loaderHandle ? reinterpret_cast<Function>(dlsym(loaderHandle, name)) : nullptr;
    if (!entry) {
        __android_log_print(ANDROID_LOG_FATAL, "TriAevum", "Missing Vulkan loader entry: %s", name);
        std::abort();
    }
    return entry;
}

// JNI codes: -1..-3 Mali, -4 known unsupported, 0 inconclusive, positive Adreno.
constexpr int kOtherGpu = -4;
constexpr int kMali = -1;
constexpr int kMaliBundled = -2;
constexpr int kMaliBundledManual = -3;
constexpr uint32_t kArmVendorId = 0x13B5;
constexpr uint32_t kQualcommVendorId = 0x5143;

constexpr int MaliFamily(std::string_view name, long pageSize) {
    // faux123 v2.0.0 has 4 KiB PT_LOAD alignment. Never match G78AE or longer model numbers.
    if (pageSize != 4096) return kMali;
    if (name.substr(0, 4) == "ARM ") name.remove_prefix(4);
    if (name.substr(0, 5) != "Mali-" && name.substr(0, 5) != "Mali ") return kMali;
    name.remove_prefix(5);
    const auto model = name.substr(0, name.find_first_of(" ("));
    if (model == "G57" || model == "G68" || model == "G78") return kMaliBundled;
    // Additional models in faux123's v2.0.0 device tests. An explicit choice
    // is still needed: the kernel and window buffers vary between devices.
    if (model == "G77" || model == "G610" || model == "G615" || model == "G710") return kMaliBundledManual;
    return kMali;
}

static_assert(MaliFamily("Mali-G57 MC2", 4096) == kMaliBundled && MaliFamily("Mali-G68", 4096) == kMaliBundled &&
              MaliFamily("ARM Mali-G78 MP14", 4096) == kMaliBundled);
static_assert(MaliFamily("Mali-G77", 4096) == kMaliBundledManual && MaliFamily("Mali G610", 4096) == kMaliBundledManual &&
              MaliFamily("Mali-G615 MC2", 4096) == kMaliBundledManual &&
              MaliFamily("ARM Mali-G710(MC10)", 4096) == kMaliBundledManual);
static_assert(MaliFamily("Mali-G52", 4096) == kMali && MaliFamily("Mali-G78AE", 4096) == kMali &&
              MaliFamily("Mali-G6150", 4096) == kMali && MaliFamily("Mali-G615", 16384) == kMali &&
              MaliFamily("Mali-G57", 16384) == kMali && MaliFamily("Mali-G710", -1) == kMali);

int GpuFamily(const VkPhysicalDeviceProperties& gpu) {
    std::string_view name(gpu.deviceName);
    if (gpu.vendorID == kArmVendorId)
        return MaliFamily(name, sysconf(_SC_PAGESIZE));
    if (gpu.vendorID != kQualcommVendorId) {
        // A name-only match enables ZIP import, never automatic driver selection.
        if (name.find("Mali") != std::string_view::npos || name.find("Immortalis") != std::string_view::npos)
            return kMali;
        if (name.find("Adreno") != std::string_view::npos) return 1;
        if (gpu.vendorID && (gpu.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ||
                            gpu.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)) return kOtherGpu;
        return 0;
    }
    if (name.substr(0, 6) != "Adreno") return 1;
    name.remove_prefix(6);
    while (!name.empty() && name.front() == ' ') name.remove_prefix(1);
    if (name.substr(0, 4) == "(TM)") name.remove_prefix(4);
    while (!name.empty() && name.front() == ' ') name.remove_prefix(1);
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    if (name.size() < 3 || !digit(name[0]) || !digit(name[1]) || !digit(name[2]) ||
        (name.size() > 3 && digit(name[3]))) return 1;
    return name[0] - '0';
}

int ProbeSystemGpuFamily() {
    void* loader = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (loader == nullptr) return 0;
    const auto create = reinterpret_cast<PFN_vkCreateInstance>(dlsym(loader, "vkCreateInstance"));
    const auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(dlsym(loader, "vkDestroyInstance"));
    const auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(
        dlsym(loader, "vkEnumeratePhysicalDevices"));
    const auto properties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
        dlsym(loader, "vkGetPhysicalDeviceProperties"));

    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    VkInstance instance{};
    int family = 0;
    if (create && destroy && enumerate && properties &&
        create(&info, nullptr, &instance) == VK_SUCCESS) {
        VkPhysicalDevice devices[16]{};
        uint32_t count = 16;
        const VkResult result = enumerate(instance, &count, devices);
        if (result == VK_SUCCESS || result == VK_INCOMPLETE) {
            for (uint32_t i = 0; i < count && i < 16; ++i) {
                VkPhysicalDeviceProperties gpu{};
                properties(devices[i], &gpu);
                const int candidate = GpuFamily(gpu);
                if (candidate == kOtherGpu) {
                    family = candidate;
                } else if (candidate != 0) {
                    family = candidate;
                    break;
                }
            }
        }
        destroy(instance, nullptr);
    }
    dlclose(loader);
    return family;
}

int SystemGpuFamily() {
    static const int family = ProbeSystemGpuFamily();
    return family;
}

constexpr bool AllowsDriver(int family, bool bundled, bool panvk) {
    // The Java side also checks the GLES renderer when Vulkan was inconclusive.
    // Imported candidates must still pass SupportsDriver before publication.
    if (family == 0 || family == kOtherGpu) return !bundled;
    if (panvk)
        return family == kMaliBundled || family == kMaliBundledManual || (!bundled && family == kMali);
    return family > 0 && (!bundled || family == 6);
}

static_assert(AllowsDriver(0, false, true) && AllowsDriver(0, false, false));
static_assert(!AllowsDriver(0, true, true) && !AllowsDriver(0, true, false));
static_assert(AllowsDriver(kOtherGpu, false, true) && AllowsDriver(kOtherGpu, false, false));
static_assert(!AllowsDriver(kOtherGpu, true, true) && !AllowsDriver(kOtherGpu, true, false));
static_assert(!AllowsDriver(6, false, true) && !AllowsDriver(kMali, false, false));

bool SupportsDriver(PFN_vkGetInstanceProcAddr getProc, VkDriverId expected) {
    if (!getProc)
        return false;
    const auto create = reinterpret_cast<PFN_vkCreateInstance>(getProc(nullptr, "vkCreateInstance"));
    if (!create)
        return false;

    const char* extensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_2;
    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo = &app;
    info.enabledExtensionCount = 2;
    info.ppEnabledExtensionNames = extensions;
    VkInstance instance{};
    if (create(&info, nullptr, &instance) != VK_SUCCESS)
        return false;

    const auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(
        getProc(instance, "vkEnumeratePhysicalDevices"));
    const auto properties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(
        getProc(instance, "vkGetPhysicalDeviceProperties2"));
    const auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(
        getProc(instance, "vkDestroyInstance"));
    const auto enumerateExtensions = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(
        getProc(instance, "vkEnumerateDeviceExtensionProperties"));
    const auto surface = getProc(instance, "vkCreateAndroidSurfaceKHR");
    bool supported = false;
    uint32_t count = 0;
    if (destroy && enumerate && properties && enumerateExtensions && surface &&
        enumerate(instance, &count, nullptr) == VK_SUCCESS && count > 0 && count <= 16) {
        std::vector<VkPhysicalDevice> devices(count);
        if (enumerate(instance, &count, devices.data()) == VK_SUCCESS) {
            for (uint32_t i = 0; i < count; ++i) {
                VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
                VkPhysicalDeviceProperties2 device{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver};
                properties(devices[i], &device);
                if (driver.driverID != expected ||
                    device.properties.apiVersion < VK_API_VERSION_1_2)
                    continue;

                if (expected == VK_DRIVER_ID_MESA_PANVK) {
                    const Fast::Renderer3ds::PicaVulkanTargets targets{
                        devices[i],
                        reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(
                            getProc(instance, "vkGetPhysicalDeviceFormatProperties")),
                        reinterpret_cast<PFN_vkGetPhysicalDeviceImageFormatProperties>(
                            getProc(instance, "vkGetPhysicalDeviceImageFormatProperties"))};
                    if (const char* missing = targets.MissingPanvkTarget()) {
                        __android_log_print(ANDROID_LOG_WARN, "TriAevum", "PanVK gpu=%s missing %s",
                                            device.properties.deviceName, missing);
                        continue;
                    }
                }

                uint32_t extensionCount = 0;
                if (enumerateExtensions(devices[i], nullptr, &extensionCount, nullptr) != VK_SUCCESS ||
                    extensionCount == 0 || extensionCount > 1024)
                    continue;
                std::vector<VkExtensionProperties> deviceExtensions(extensionCount);
                if (enumerateExtensions(devices[i], nullptr, &extensionCount, deviceExtensions.data()) != VK_SUCCESS)
                    continue;
                for (uint32_t extension = 0; extension < extensionCount; ++extension) {
                    if (std::strcmp(deviceExtensions[extension].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
                        supported = true;
                        break;
                    }
                }
                if (supported) {
                    __android_log_print(ANDROID_LOG_INFO, "TriAevum", "Vulkan gpu=%s driver=%s info=%s",
                        device.properties.deviceName, driver.driverName, driver.driverInfo);
                    break;
                }
            }
        }
    }
    if (destroy)
        destroy(instance, nullptr);
    return supported;
}

std::string Directory(JNIEnv* env, jstring path) {
    const char* value = env->GetStringUTFChars(path, nullptr);
    if (!value)
        return {};
    std::string directory = std::string(value) + "/";
    env->ReleaseStringUTFChars(path, value);
    return directory;
}
}

#include "android_vulkan_dispatch.inc"

// SDL and NRI obtain this symbol through dlsym on the proxy library.
extern "C" VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(
    VkInstance instance, const char* name) {
    return __wrap_vkGetInstanceProcAddr(instance, name);
}

extern "C" JNIEXPORT jint JNICALL
Java_org_triaevum_android_TurnipDriver_systemGpuFamily(JNIEnv*, jclass) {
    return SystemGpuFamily();
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_triaevum_android_TurnipDriver_selectNative(
    JNIEnv* env, jclass, jstring nativeDir, jstring driverDir, jboolean bundled, jboolean panvk) {
    if (!AllowsDriver(SystemGpuFamily(), bundled, panvk))
        return JNI_FALSE;
    const auto expected = panvk ? VK_DRIVER_ID_MESA_PANVK : VK_DRIVER_ID_MESA_TURNIP;
    const char* library = panvk ? "libvulkan_panfrost.so" : (bundled ? "libturnip_bundled.so" : "libturnip.so");
    const std::string hooks = Directory(env, nativeDir);
    if (hooks.empty())
        return JNI_FALSE;
    const std::string driver = Directory(env, driverDir);
    if (driver.empty())
        return JNI_FALSE;

    std::lock_guard lock(loaderMutex);
    if (loaderHandle)
        return selectedDriver == expected ? JNI_TRUE : JNI_FALSE;
    void* handle = adrenotools_open_libvulkan(RTLD_NOW | RTLD_LOCAL, ADRENOTOOLS_DRIVER_CUSTOM,
        nullptr, hooks.c_str(), driver.c_str(), library, nullptr, nullptr);
    if (!handle)
        return JNI_FALSE;
    auto getProc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(handle, "vkGetInstanceProcAddr"));
    // AdrenoTools can transparently return the system HAL. Require the requested
    // Mesa driver on the actual Vulkan instance before publishing the proxy.
    if (!SupportsDriver(getProc, expected)) {
        __android_log_print(ANDROID_LOG_WARN, "TriAevum", "Rejected %s: driver identity, Vulkan 1.2, targets or WSI", library);
        dlclose(handle);
        return JNI_FALSE;
    }

    const std::string proxy = hooks + "libtriaevum_vulkan.so";
    const char* loaderKey = panvk ? "TRIAEVUM_ANDROID_PANVK_LOADER" : "TRIAEVUM_ANDROID_TURNIP_LOADER";
    if (setenv(loaderKey, proxy.c_str(), 1) != 0 ||
        setenv("SDL_VULKAN_LIBRARY", proxy.c_str(), 1) != 0) {
        unsetenv(loaderKey);
        dlclose(handle);
        return JNI_FALSE;
    }
    loaderHandle = handle;
    selectedDriver = expected;
    return JNI_TRUE;
}
