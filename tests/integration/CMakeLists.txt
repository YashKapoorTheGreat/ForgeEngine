add_executable(forge_integration_tests
    test_golden_render.cpp
)

target_link_libraries(forge_integration_tests
    PRIVATE
        forge::render
        forge::assets
        forge::rhi
        forge::core
        forge::gameplay
        forge::physics
        forge::peak_climber_lib
        forge::metro_dash_lib
        forge::hollowveil_lib
        forge::blockforge_lib
        forge::apex_drop_lib
        Catch2::Catch2WithMain
)

forge_set_compiler_warnings(forge_integration_tests)
forge_enable_sanitizers(forge_integration_tests)

include(Catch)
catch_discover_tests(forge_integration_tests)
