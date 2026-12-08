add_library(forge_hollowveil_lib STATIC
    src/HollowData.cpp
    src/HollowWorld.cpp
)

add_library(forge::hollowveil_lib ALIAS forge_hollowveil_lib)

target_include_directories(forge_hollowveil_lib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(forge_hollowveil_lib
    PUBLIC
        forge::core
        forge::platform
        forge::assets
        forge::render
        forge::audio
        forge::gameplay
)

forge_set_compiler_warnings(forge_hollowveil_lib)
forge_enable_sanitizers(forge_hollowveil_lib)

if(ANDROID)
    add_library(forge_hollowveil SHARED
        src/MainApp.cpp
    )
    set_target_properties(forge_hollowveil PROPERTIES OUTPUT_NAME "hollowveil")
    target_link_options(forge_hollowveil PRIVATE
        "-Wl,-u,JNI_OnLoad"
        "-Wl,--export-dynamic-symbol=JNI_OnLoad"
        "-Wl,--export-dynamic-symbol=SDL_main"
    )
else()
    add_executable(forge_hollowveil
        src/MainApp.cpp
    )
endif()

target_link_libraries(forge_hollowveil
    PRIVATE
        forge::hollowveil_lib
)

forge_set_compiler_warnings(forge_hollowveil)
forge_enable_sanitizers(forge_hollowveil)
