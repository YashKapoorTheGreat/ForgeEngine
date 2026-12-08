find_package(Lua REQUIRED)
find_package(sol2 CONFIG REQUIRED)

add_library(forge_scripting STATIC
    src/ScriptHost.cpp
)

add_library(forge::scripting ALIAS forge_scripting)

target_include_directories(forge_scripting
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${LUA_INCLUDE_DIR}
)

target_link_libraries(forge_scripting
    PUBLIC
        forge::core
        forge::platform
    PRIVATE
        ${LUA_LIBRARIES}
        sol2::sol2
)

forge_set_compiler_warnings(forge_scripting)
forge_enable_sanitizers(forge_scripting)
