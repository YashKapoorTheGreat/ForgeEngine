find_package(imgui CONFIG REQUIRED)
find_package(imguizmo CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)

add_library(forge_editor_core STATIC
    src/EditorCore.cpp
)
add_library(forge::editor_core ALIAS forge_editor_core)
target_include_directories(forge_editor_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(forge_editor_core PUBLIC forge::core forge::assets forge::platform)
forge_set_compiler_warnings(forge_editor_core)
forge_enable_sanitizers(forge_editor_core)

add_executable(forge_editor
    src/main.cpp
    src/ImGuiRhiRenderer.cpp
)

target_link_libraries(forge_editor
    PRIVATE
        forge::editor_core
        forge::render
        forge::rhi
        forge::assets
        forge::physics
        forge::audio
        forge::gameplay
        forge::core
        forge::platform
        imgui::imgui
        imguizmo::imguizmo
        SDL3::SDL3
)

forge_set_compiler_warnings(forge_editor)
forge_enable_sanitizers(forge_editor)
