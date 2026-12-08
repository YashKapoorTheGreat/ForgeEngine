add_library(forge_rhi STATIC
    src/VulkanDevice.cpp
)

add_library(forge::rhi ALIAS forge_rhi)

target_include_directories(forge_rhi
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(forge_rhi
    PUBLIC
        forge::core
        forge::platform
    PRIVATE
        Vulkan::Headers
        volk::volk
        GPUOpen::VulkanMemoryAllocator
)

forge_set_compiler_warnings(forge_rhi)
forge_enable_sanitizers(forge_rhi)
