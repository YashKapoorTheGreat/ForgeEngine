add_library(forge_apex_drop_lib STATIC
    src/ApexData.cpp
    src/ApexWorld.cpp
)

add_library(forge::apex_drop_lib ALIAS forge_apex_drop_lib)

target_include_directories(forge_apex_drop_lib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(forge_apex_drop_lib
    PUBLIC
        forge::core
        forge::platform
        forge::assets
        forge::render
        forge::audio
        forge::gameplay
        forge::net
)

forge_set_compiler_warnings(forge_apex_drop_lib)
forge_enable_sanitizers(forge_apex_drop_lib)

if(ANDROID)
    add_library(forge_apex_drop SHARED
        src/MainApp.cpp
    )
    set_target_properties(forge_apex_drop PROPERTIES OUTPUT_NAME "apex_drop")
    target_link_options(forge_apex_drop PRIVATE
        "-Wl,-u,JNI_OnLoad"
        "-Wl,--export-dynamic-symbol=JNI_OnLoad"
        "-Wl,--export-dynamic-symbol=SDL_main"
    )
else()
    add_executable(forge_apex_drop
        src/MainApp.cpp
    )
endif()

target_link_libraries(forge_apex_drop
    PRIVATE
        forge::apex_drop_lib
)

forge_set_compiler_warnings(forge_apex_drop)
forge_enable_sanitizers(forge_apex_drop)
