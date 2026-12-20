if(NOT NRI_SOURCE_DIR)
    message(FATAL_ERROR "NRI_SOURCE_DIR is required")
endif()
set(path "${NRI_SOURCE_DIR}/CMakeLists.txt")
file(READ "${path}" source)
set(old "if(NOT (WIN32 OR CMAKE_SYSTEM_NAME STREQUAL \"Linux\" OR APPLE))")
set(new "if(NOT (WIN32 OR CMAKE_SYSTEM_NAME STREQUAL \"Linux\" OR APPLE OR ANDROID))")
string(FIND "${source}" "${new}" patched)
if(patched EQUAL -1)
    string(FIND "${source}" "${old}" location)
    if(location EQUAL -1)
        message(FATAL_ERROR "Pinned NRI platform check changed; review the Android patch")
    endif()
    string(REPLACE "${old}" "${new}" source "${source}")
    file(WRITE "${path}" "${source}")
endif()

# Wrapped handles must use the same loader even during adapter identification,
# which runs before DeviceVK loads the descriptor's libraryPath.
set(path "${NRI_SOURCE_DIR}/Source/Creation/Creation.cpp")
file(READ "${path}" source)
set(old_signature "VkPhysicalDevice precreatedPhysicalDevice) {")
set(new_signature "VkPhysicalDevice precreatedPhysicalDevice, const char* libraryPath = nullptr) {")
set(old_load "Library* loader = LoadSharedLibrary(NRI_VULKAN_LOADER_NAME);")
set(new_load "Library* loader = LoadSharedLibrary(libraryPath ? libraryPath : NRI_VULKAN_LOADER_NAME);")
set(old_call "UpdateAdaptersVK(&adapterDesc, unused, (VkPhysicalDevice)deviceCreationVKDesc.vkPhysicalDevice);")
set(new_call "UpdateAdaptersVK(&adapterDesc, unused, (VkPhysicalDevice)deviceCreationVKDesc.vkPhysicalDevice, deviceCreationVKDesc.libraryPath);")
string(FIND "${source}" "${new_signature}" patched)
if(patched EQUAL -1)
    foreach(part signature load call)
        string(FIND "${source}" "${old_${part}}" location)
        if(location EQUAL -1)
            message(FATAL_ERROR "Pinned NRI adapter ${part} changed; review the loader patch")
        endif()
        string(REPLACE "${old_${part}}" "${new_${part}}" source "${source}")
    endforeach()
    file(WRITE "${path}" "${source}")
endif()

# PanVK can expose 65536 for both framebuffer axes. Narrowing to NRI's
# uint16_t Dim_t first gives zero, so BeginRendering clamps every area to 0x0.
set(path "${NRI_SOURCE_DIR}/Source/VK/DeviceVK.hpp")
file(READ "${path}" source)
set(old [=[        m_Desc.dimensions.attachmentMaxDim = (Dim_t)std::min(limits.maxFramebufferWidth, limits.maxFramebufferHeight);
        m_Desc.dimensions.attachmentLayerMaxNum = (Dim_t)limits.maxFramebufferLayers;
        m_Desc.dimensions.texture1DMaxDim = (Dim_t)limits.maxImageDimension1D;
        m_Desc.dimensions.texture2DMaxDim = (Dim_t)limits.maxImageDimension2D;
        m_Desc.dimensions.texture3DMaxDim = (Dim_t)limits.maxImageDimension3D;
        m_Desc.dimensions.textureLayerMaxNum = (Dim_t)limits.maxImageArrayLayers;]=])
set(new [=[        // Saturate Vulkan limits before narrowing to NRI dimensions.
        constexpr auto nriDimension = [](uint32_t value) -> Dim_t {
            return static_cast<Dim_t>(std::min<uint32_t>(value, UINT16_MAX));
        };
        static_assert(nriDimension(16384) == 16384 && nriDimension(65536) == 65535);
        m_Desc.dimensions.attachmentMaxDim = nriDimension(std::min(limits.maxFramebufferWidth, limits.maxFramebufferHeight));
        m_Desc.dimensions.attachmentLayerMaxNum = nriDimension(limits.maxFramebufferLayers);
        m_Desc.dimensions.texture1DMaxDim = nriDimension(limits.maxImageDimension1D);
        m_Desc.dimensions.texture2DMaxDim = nriDimension(limits.maxImageDimension2D);
        m_Desc.dimensions.texture3DMaxDim = nriDimension(limits.maxImageDimension3D);
        m_Desc.dimensions.textureLayerMaxNum = nriDimension(limits.maxImageArrayLayers);]=])
string(FIND "${source}" "${new}" patched)
if(patched EQUAL -1)
    string(FIND "${source}" "${old}" location)
    if(location EQUAL -1)
        message(FATAL_ERROR "Pinned NRI Vulkan dimension limits changed; review the saturation patch")
    endif()
    string(REPLACE "${old}" "${new}" source "${source}")
    file(WRITE "${path}" "${source}")
endif()

# PanVK on pre-v10 Mali can report timestampPeriod == 0 and no timestamp
# bits. NRI computes the frequency even when no queue supports timestamps.
# Avoid converting infinity to uint64_t. Keep the queue feature checks intact.
set(old [=[        m_Desc.other.timestampFrequencyHz = uint64_t(1e9 / double(limits.timestampPeriod) + 0.5);]=])
set(new [=[        constexpr auto nriTimestampFrequency = [](double period) -> uint64_t {
            if (!(period > 0.0)) return 0;
            const double hz = 1e9 / period + 0.5;
            return hz < double(UINT64_MAX) ? uint64_t(hz) : 0;
        };
        static_assert(nriTimestampFrequency(0.0) == 0 && nriTimestampFrequency(2.5) == 400000000);
        m_Desc.other.timestampFrequencyHz = nriTimestampFrequency(limits.timestampPeriod);]=])
string(FIND "${source}" "${new}" patched)
if(patched EQUAL -1)
    string(FIND "${source}" "${old}" location)
    if(location EQUAL -1)
        message(FATAL_ERROR "Pinned NRI timestamp calculation changed; review the zero-period guard")
    endif()
    string(REPLACE "${old}" "${new}" source "${source}")
    file(WRITE "${path}" "${source}")
endif()
