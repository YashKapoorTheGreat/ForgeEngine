set(FORGE_PHYSICS_SOURCES src/Physics2D.cpp)
if(FORGE_BUILD_PHYSICS3D)
    list(APPEND FORGE_PHYSICS_SOURCES src/Physics3D.cpp)
endif()

add_library(forge_physics STATIC ${FORGE_PHYSICS_SOURCES})

add_library(forge::physics ALIAS forge_physics)

target_include_directories(forge_physics
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(forge_physics
    PUBLIC
        forge::core
    PRIVATE
        box2d::box2d
        $<$<BOOL:${FORGE_BUILD_PHYSICS3D}>:Jolt::Jolt>
)

forge_set_compiler_warnings(forge_physics)
forge_enable_sanitizers(forge_physics)
