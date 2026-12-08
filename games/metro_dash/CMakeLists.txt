add_library(forge_metro_dash_lib STATIC
    src/DashData.cpp
    src/DashWorld.cpp
)

add_library(forge::metro_dash_lib ALIAS forge_metro_dash_lib)

target_include_directories(forge_metro_dash_lib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(forge_metro_dash_lib
    PUBLIC
        forge::core
        forge::platform
        forge::assets
        forge::render
        forge::audio
        forge::gameplay
)

forge_set_compiler_warnings(forge_metro_dash_lib)
forge_enable_sanitizers(forge_metro_dash_lib)

if(ANDROID)
    add_library(forge_metro_dash SHARED
        src/MainApp.cpp
    )
    set_target_properties(forge_metro_dash PROPERTIES OUTPUT_NAME "metro_dash")
    target_link_options(forge_metro_dash PRIVATE
        "-Wl,-u,JNI_OnLoad"
        "-Wl,--export-dynamic-symbol=JNI_OnLoad"
        "-Wl,--export-dynamic-symbol=SDL_main"
    )
else()
    add_executable(forge_metro_dash
        src/MainApp.cpp
    )
endif()

target_link_libraries(forge_metro_dash
    PRIVATE
        forge::metro_dash_lib
)

forge_set_compiler_warnings(forge_metro_dash)
forge_enable_sanitizers(forge_metro_dash)
