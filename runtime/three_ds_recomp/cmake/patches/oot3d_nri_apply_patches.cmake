# Use the same ordered list for fetched and existing NRI trees. Multiple
# COMMANDs in one execute_process run concurrently and can lose edits to
# DeviceVK.hpp or CMakeLists.txt. Keep each script's variables local.
function(oot3d_nri_apply name)
    include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/${name}.cmake")
endfunction()

oot3d_nri_apply(nri_android_platform)
oot3d_nri_apply(oot3d_nri_ngx_version)
oot3d_nri_apply(oot3d_nri_dlss_capability)
oot3d_nri_apply(oot3d_nri_vulkan12_shaders)
oot3d_nri_apply(oot3d_nri_vulkan12_depth_resolve)
oot3d_nri_apply(nri_graphics_pipeline_libraries)
oot3d_nri_apply(oot3d_nri_storage_view_sampled)
oot3d_nri_apply(oot3d_nri_unbound_color_attachments)
oot3d_nri_apply(nri_destroy_lifetime)
