#pragma once

#include "forge/assets/AssetTypes.hpp"
#include "forge/core/JobSystem.hpp"

#include <filesystem>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace forge::assets {

/// @brief Thread-safe asset cache and async loader backed by JobSystem.
class AssetManager {
public:
    explicit AssetManager(forge::core::JobSystem& jobs) : m_jobs(jobs) {}

    [[nodiscard]] std::future<std::shared_ptr<const MeshData>> LoadMeshAsync(
        const std::filesystem::path& path);
    [[nodiscard]] std::future<std::shared_ptr<const TextureData>> LoadTextureAsync(
        const std::filesystem::path& path);

    [[nodiscard]] std::shared_ptr<const MeshData> GetCachedMesh(const std::string& key) const;
    [[nodiscard]] std::shared_ptr<const TextureData> GetCachedTexture(const std::string& key) const;
    void ClearCache();

private:
    forge::core::JobSystem& m_jobs;
    mutable std::mutex m_mutex;
    std::unordered_map<std::string, std::shared_ptr<const MeshData>> m_meshes;
    std::unordered_map<std::string, std::shared_ptr<const TextureData>> m_textures;
};

} // namespace forge::assets
