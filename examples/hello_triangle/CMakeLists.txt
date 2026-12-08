add_executable(forge_hello_triangle
    src/main.cpp
)

target_link_libraries(forge_hello_triangle
    PRIVATE
        forge::core
        forge::platform
        Vulkan::Headers
        volk::volk
)

forge_set_compiler_warnings(forge_hello_triangle)
forge_enable_sanitizers(forge_hello_triangle)
