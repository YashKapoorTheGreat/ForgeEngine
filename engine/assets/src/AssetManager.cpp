#include "forge/assets/AssetManager.hpp"

#include "forge/assets/AssetImporters.hpp"

namespace forge::assets {

std::future<std::shared_ptr<const MeshData>> AssetManager::LoadMeshAsync(
    const std::filesystem::path& path) {
    const std::string key = path.string();
    if (auto cached = GetCachedMesh(key)) {
        std::promise<std::shared_ptr<const MeshData>> p;
        p.set_value(std::move(cached));
        return p.get_future();
    }

    return m_jobs.Submit([this, path, key]() -> std::shared_ptr<const MeshData> {
        std::shared_ptr<const MeshData> result;
        if (key == "procedural:cube") {
            result = std::make_shared<MeshData>(CreateCubeMesh());
        } else if (key == "procedural:sphere") {
            result = std::make_shared<MeshData>(CreateSphereMesh());
        } else if (key == "procedural:plane") {
            result = std::make_shared<MeshData>(CreatePlaneMesh());
        } else if (auto loaded = LoadGltfMesh(path)) {
            result = std::make_shared<MeshData>(std::move(*loaded));
        }

        if (result != nullptr) {
            std::scoped_lock lock(m_mutex);
            m_meshes[key] = result;
        }
        return result;
    });
}

std::future<std::shared_ptr<const TextureData>> AssetManager::LoadTextureAsync(
    const std::filesystem::path& path) {
    const std::string key = path.string();
    if (auto cached = GetCachedTexture(key)) {
        std::promise<std::shared_ptr<const TextureData>> p;
        p.set_value(std::move(cached));
        return p.get_future();
    }

    return m_jobs.Submit([this, path, key]() -> std::shared_ptr<const TextureData> {
        std::shared_ptr<const TextureData> result;
        if (auto loaded = LoadTextureFromFile(path)) {
            result = std::make_shared<TextureData>(std::move(*loaded));
            std::scoped_lock lock(m_mutex);
            m_textures[key] = result;
        }
        return result;
    });
}

std::shared_ptr<const MeshData> AssetManager::GetCachedMesh(const std::string& key) const {
    std::scoped_lock lock(m_mutex);
    const auto it = m_meshes.find(key);
    return it != m_meshes.end() ? it->second : nullptr;
}

std::shared_ptr<const TextureData> AssetManager::GetCachedTexture(const std::string& key) const {
    std::scoped_lock lock(m_mutex);
    const auto it = m_textures.find(key);
    return it != m_textures.end() ? it->second : nullptr;
}

void AssetManager::ClearCache() {
    std::scoped_lock lock(m_mutex);
    m_meshes.clear();
    m_textures.clear();
}

} // namespace forge::assets
