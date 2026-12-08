add_executable(forge_pbr_demo
    src/main.cpp
)

target_link_libraries(forge_pbr_demo
    PRIVATE
        forge::render
        forge::assets
        forge::rhi
        forge::core
        forge::platform
)

forge_set_compiler_warnings(forge_pbr_demo)
forge_enable_sanitizers(forge_pbr_demo)
