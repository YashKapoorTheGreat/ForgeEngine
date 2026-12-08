add_executable(forge_sandbox_demo
    src/main.cpp
)

target_link_libraries(forge_sandbox_demo
    PRIVATE
        forge::physics
        forge::audio
        forge::gameplay
        forge::scripting
        forge::render
        forge::assets
        forge::rhi
        forge::core
        forge::platform
)

forge_set_compiler_warnings(forge_sandbox_demo)
forge_enable_sanitizers(forge_sandbox_demo)
