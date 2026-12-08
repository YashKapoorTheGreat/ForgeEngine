add_library(hot_reload_sample SHARED
    hot_reload_sample.cpp
)
target_link_libraries(hot_reload_sample PRIVATE forge::scripting forge::core)

add_executable(forge_unit_tests
    test_math.cpp
    test_allocator.cpp
    test_job_system.cpp
    test_ecs.cpp
    test_input.cpp
    test_serialization.cpp
    test_gameplay.cpp
    test_editor.cpp
)

add_dependencies(forge_unit_tests hot_reload_sample)

target_link_libraries(forge_unit_tests
    PRIVATE
        forge::core
        forge::platform
        forge::assets
        forge::physics
        forge::audio
        forge::gameplay
        forge::scripting
        forge::editor_core
        forge::peak_climber_lib
        forge::metro_dash_lib
        forge::hollowveil_lib
        forge::blockforge_lib
        forge::apex_drop_lib
        forge::net
        Catch2::Catch2WithMain
)

forge_set_compiler_warnings(forge_unit_tests)
forge_enable_sanitizers(forge_unit_tests)

include(Catch)
catch_discover_tests(forge_unit_tests)
