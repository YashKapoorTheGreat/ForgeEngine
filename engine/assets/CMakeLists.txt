find_path(CGLTF_INCLUDE_DIRS "cgltf.h" REQUIRED)
find_package(Stb REQUIRED)

add_library(forge_assets STATIC
    src/AssetTypes.cpp
    src/AssetImporters.cpp
    src/AssetManager.cpp
    src/SceneSerializer.cpp
)

add_library(forge::assets ALIAS forge_assets)

target_include_directories(forge_assets
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CGLTF_INCLUDE_DIRS}
        ${Stb_INCLUDE_DIR}
)

target_link_libraries(forge_assets
    PUBLIC
        forge::core
        forge::platform
)

forge_set_compiler_warnings(forge_assets)
forge_enable_sanitizers(forge_assets)
