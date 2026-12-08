add_library(forge_blockforge_lib STATIC
    src/VoxelData.cpp
    src/VoxelWorld.cpp
)

add_library(forge::blockforge_lib ALIAS forge_blockforge_lib)

target_include_directories(forge_blockforge_lib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(forge_blockforge_lib
    PUBLIC
        forge::core
        forge::platform
        forge::assets
        forge::render
        forge::audio
        forge::gameplay
)

forge_set_compiler_warnings(forge_blockforge_lib)
forge_enable_sanitizers(forge_blockforge_lib)

if(ANDROID)
    add_library(forge_blockforge SHARED
        src/MainApp.cpp
    )
    set_target_properties(forge_blockforge PROPERTIES OUTPUT_NAME "blockforge")
    target_link_options(forge_blockforge PRIVATE
        "-Wl,-u,JNI_OnLoad"
        "-Wl,--export-dynamic-symbol=JNI_OnLoad"
        "-Wl,--export-dynamic-symbol=SDL_main"
    )
else()
    add_executable(forge_blockforge
        src/MainApp.cpp
    )
endif()

target_link_libraries(forge_blockforge
    PRIVATE
        forge::blockforge_lib
)

forge_set_compiler_warnings(forge_blockforge)
forge_enable_sanitizers(forge_blockforge)
