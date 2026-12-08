add_library(forge_render STATIC
    src/IblGenerator.cpp
    src/Renderer.cpp
)

add_library(forge::render ALIAS forge_render)

target_include_directories(forge_render
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(forge_render
    PUBLIC
        forge::core
        forge::rhi
        forge::assets
)

forge_set_compiler_warnings(forge_render)
forge_enable_sanitizers(forge_render)
