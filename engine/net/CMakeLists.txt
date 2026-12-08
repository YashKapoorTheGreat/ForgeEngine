add_library(forge_net STATIC
    src/NetSession.cpp
)

add_library(forge::net ALIAS forge_net)

target_include_directories(forge_net
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(forge_net
    PUBLIC
        forge::core
    PRIVATE
        $<$<PLATFORM_ID:Windows>:ws2_32>
)

forge_set_compiler_warnings(forge_net)
forge_enable_sanitizers(forge_net)
