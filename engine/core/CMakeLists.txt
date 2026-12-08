add_library(forge_core STATIC
    src/Log.cpp
    src/Allocator.cpp
    src/JobSystem.cpp
)

add_library(forge::core ALIAS forge_core)

target_include_directories(forge_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(forge_core
    PUBLIC
        GLM_FORCE_RADIANS
        GLM_FORCE_DEPTH_ZERO_TO_ONE
)

target_link_libraries(forge_core
    PUBLIC
        EnTT::EnTT
        glm::glm
        spdlog::spdlog
        nlohmann_json::nlohmann_json
        $<$<PLATFORM_ID:Android>:android>
        $<$<PLATFORM_ID:Android>:log>
)

forge_set_compiler_warnings(forge_core)
forge_enable_sanitizers(forge_core)
