add_library(forge_peak_climber_lib STATIC
    src/GameData.cpp
    src/GameWorld.cpp
)

add_library(forge::peak_climber_lib ALIAS forge_peak_climber_lib)

target_include_directories(forge_peak_climber_lib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(forge_peak_climber_lib
    PUBLIC
        forge::core
        forge::platform
        forge::assets
        forge::render
        forge::physics
        forge::audio
        forge::gameplay
)

forge_set_compiler_warnings(forge_peak_climber_lib)
forge_enable_sanitizers(forge_peak_climber_lib)

if(ANDROID)
    add_library(forge_peak_climber SHARED
        src/MainApp.cpp
    )
    set_target_properties(forge_peak_climber PROPERTIES OUTPUT_NAME "peak_climber")
    target_link_options(forge_peak_climber PRIVATE
        "-Wl,-u,JNI_OnLoad"
        "-Wl,--export-dynamic-symbol=JNI_OnLoad"
        "-Wl,--export-dynamic-symbol=SDL_main"
    )
else()
    add_executable(forge_peak_climber
        src/MainApp.cpp
    )
endif()

target_link_libraries(forge_peak_climber
    PRIVATE
        forge::peak_climber_lib
)

forge_set_compiler_warnings(forge_peak_climber)
forge_enable_sanitizers(forge_peak_climber)
