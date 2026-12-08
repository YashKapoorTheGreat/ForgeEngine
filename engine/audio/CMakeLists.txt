find_path(MINIAUDIO_INCLUDE_DIRS "miniaudio.h" REQUIRED)

add_library(forge_audio STATIC
    src/AudioEngine.cpp
)

add_library(forge::audio ALIAS forge_audio)

target_include_directories(forge_audio
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${MINIAUDIO_INCLUDE_DIRS}
)

target_link_libraries(forge_audio
    PUBLIC
        forge::core
)

forge_set_compiler_warnings(forge_audio)
forge_enable_sanitizers(forge_audio)
