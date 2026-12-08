add_library(forge_gameplay STATIC
    src/InputMapping.cpp
    src/CharacterMotor.cpp
    src/GameCameras.cpp
    src/GameSettings.cpp
    src/SaveSystem.cpp
    src/Localization.cpp
    src/Particles.cpp
    src/Pathfinding.cpp
    src/UiToolkit.cpp
    src/Animation.cpp
)

add_library(forge::gameplay ALIAS forge_gameplay)

target_include_directories(forge_gameplay
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(forge_gameplay
    PUBLIC
        forge::core
        forge::platform
        forge::render
)

forge_set_compiler_warnings(forge_gameplay)
forge_enable_sanitizers(forge_gameplay)
