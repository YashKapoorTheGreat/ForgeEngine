add_library(forge_platform STATIC
    src/Input.cpp
    src/Window.cpp
    src/FileSystem.cpp
    src/DynamicLibrary.cpp
)

add_library(forge::platform ALIAS forge_platform)

target_include_directories(forge_platform
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(forge_platform
    PRIVATE
        SDL3::SDL3
)

forge_set_compiler_warnings(forge_platform)
forge_enable_sanitizers(forge_platform)
