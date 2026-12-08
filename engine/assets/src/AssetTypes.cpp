#include "forge/assets/AssetTypes.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>

namespace forge::assets {

void MeshData::RecalculateBounds() {
    if (vertices.empty()) {
        bounds = {};
        return;
    }
    forge::math::Vec3 mn(std::numeric_limits<float>::max());
    forge::math::Vec3 mx(std::numeric_limits<float>::lowest());
    for (const auto& v : vertices) {
        mn = glm::min(mn, v.position);
        mx = glm::max(mx, v.position);
    }
    bounds = {mn, mx};
}

void MeshData::ComputeTangents() {
    if (vertices.empty() || indices.size() < 3) {
        return;
    }
    std::vector<forge::math::Vec3> tan1(vertices.size(), forge::math::Vec3(0.0f));
    std::vector<forge::math::Vec3> tan2(vertices.size(), forge::math::Vec3(0.0f));

    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const std::uint32_t i0 = indices[i];
        const std::uint32_t i1 = indices[i + 1];
        const std::uint32_t i2 = indices[i + 2];
        if (i0 >= vertices.size() || i1 >= vertices.size() || i2 >= vertices.size()) {
            continue;
        }
        const auto& v0 = vertices[i0];
        const auto& v1 = vertices[i1];
        const auto& v2 = vertices[i2];

        const forge::math::Vec3 e1 = v1.position - v0.position;
        const forge::math::Vec3 e2 = v2.position - v0.position;
        const forge::math::Vec2 d1 = v1.uv - v0.uv;
        const forge::math::Vec2 d2 = v2.uv - v0.uv;

        const float det = d1.x * d2.y - d2.x * d1.y;
        const float r = std::abs(det) > 1e-8f ? 1.0f / det : 0.0f;
        const forge::math::Vec3 sdir = (e1 * d2.y - e2 * d1.y) * r;
        const forge::math::Vec3 tdir = (e2 * d1.x - e1 * d2.x) * r;

        tan1[i0] += sdir;
        tan1[i1] += sdir;
        tan1[i2] += sdir;
        tan2[i0] += tdir;
        tan2[i1] += tdir;
        tan2[i2] += tdir;
    }

    for (std::size_t i = 0; i < vertices.size(); ++i) {
        const forge::math::Vec3 n = glm::normalize(vertices[i].normal);
        const forge::math::Vec3 t = tan1[i];
        if (glm::length(t) < 1e-6f) {
            const forge::math::Vec3 up =
                std::abs(n.y) < 0.999f ? forge::math::Vec3(0, 1, 0) : forge::math::Vec3(1, 0, 0);
            const forge::math::Vec3 fallback = glm::normalize(glm::cross(up, n));
            vertices[i].tangent = forge::math::Vec4(fallback, 1.0f);
        } else {
            const forge::math::Vec3 ortho = glm::normalize(t - n * glm::dot(n, t));
            const float w = glm::dot(glm::cross(n, t), tan2[i]) < 0.0f ? -1.0f : 1.0f;
            vertices[i].tangent = forge::math::Vec4(ortho, w);
        }
    }
}

bool MeshData::SaveCooked(const std::filesystem::path& path) const {
    if (path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    const std::uint32_t magic = kMagic;
    const std::uint32_t version = kVersion;
    const std::uint32_t vCount = static_cast<std::uint32_t>(vertices.size());
    const std::uint32_t iCount = static_cast<std::uint32_t>(indices.size());
    const std::uint8_t skinFlag = hasSkin ? 1 : 0;

    out.write(reinterpret_cast<const char*>(&magic), sizeof(magic));
    out.write(reinterpret_cast<const char*>(&version), sizeof(version));
    out.write(reinterpret_cast<const char*>(&vCount), sizeof(vCount));
    out.write(reinterpret_cast<const char*>(&iCount), sizeof(iCount));
    out.write(reinterpret_cast<const char*>(&bounds), sizeof(bounds));
    out.write(reinterpret_cast<const char*>(&skinFlag), sizeof(skinFlag));
    if (vCount > 0) {
        out.write(reinterpret_cast<const char*>(vertices.data()),
                  static_cast<std::streamsize>(vCount * sizeof(Vertex)));
    }
    if (iCount > 0) {
        out.write(reinterpret_cast<const char*>(indices.data()),
                  static_cast<std::streamsize>(iCount * sizeof(std::uint32_t)));
    }
    return out.good();
}

bool MeshData::LoadCooked(const std::filesystem::path& path, MeshData& outMesh) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }

    std::uint32_t magic = 0;
    std::uint32_t version = 0;
    std::uint32_t vCount = 0;
    std::uint32_t iCount = 0;
    std::uint8_t skinFlag = 0;
    in.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    in.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (magic != kMagic || version != kVersion) {
        return false;
    }

    in.read(reinterpret_cast<char*>(&vCount), sizeof(vCount));
    in.read(reinterpret_cast<char*>(&iCount), sizeof(iCount));
    in.read(reinterpret_cast<char*>(&outMesh.bounds), sizeof(outMesh.bounds));
    in.read(reinterpret_cast<char*>(&skinFlag), sizeof(skinFlag));
    outMesh.hasSkin = skinFlag != 0;

    outMesh.vertices.resize(vCount);
    outMesh.indices.resize(iCount);
    if (vCount > 0) {
        in.read(reinterpret_cast<char*>(outMesh.vertices.data()),
                static_cast<std::streamsize>(vCount * sizeof(Vertex)));
    }
    if (iCount > 0) {
        in.read(reinterpret_cast<char*>(outMesh.indices.data()),
                static_cast<std::streamsize>(iCount * sizeof(std::uint32_t)));
    }
    return in.good();
}

bool TextureData::SaveCooked(const std::filesystem::path& path) const {
    if (path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    const std::uint32_t magic = kMagic;
    const std::uint32_t version = kVersion;
    out.write(reinterpret_cast<const char*>(&magic), sizeof(magic));
    out.write(reinterpret_cast<const char*>(&version), sizeof(version));
    out.write(reinterpret_cast<const char*>(&width), sizeof(width));
    out.write(reinterpret_cast<const char*>(&height), sizeof(height));
    const std::uint32_t byteCount = static_cast<std::uint32_t>(rgbaPixels.size());
    out.write(reinterpret_cast<const char*>(&byteCount), sizeof(byteCount));
    if (byteCount > 0) {
        out.write(reinterpret_cast<const char*>(rgbaPixels.data()),
                  static_cast<std::streamsize>(byteCount));
    }
    return out.good();
}

bool TextureData::LoadCooked(const std::filesystem::path& path, TextureData& outTex) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    std::uint32_t magic = 0;
    std::uint32_t version = 0;
    in.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    in.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (magic != kMagic || version != kVersion) {
        return false;
    }
    std::uint32_t byteCount = 0;
    in.read(reinterpret_cast<char*>(&outTex.width), sizeof(outTex.width));
    in.read(reinterpret_cast<char*>(&outTex.height), sizeof(outTex.height));
    in.read(reinterpret_cast<char*>(&byteCount), sizeof(byteCount));
    outTex.rgbaPixels.resize(byteCount);
    if (byteCount > 0) {
        in.read(reinterpret_cast<char*>(outTex.rgbaPixels.data()),
                static_cast<std::streamsize>(byteCount));
    }
    return in.good();
}

} // namespace forge::assets
