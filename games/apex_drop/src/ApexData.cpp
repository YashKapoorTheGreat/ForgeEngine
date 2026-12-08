#include "apex_drop/ApexData.hpp"

#include "forge/gameplay/SaveSystem.hpp"

#include <algorithm>
#include <cmath>

namespace apex_drop {

namespace {

float Hash2D(int x, int z, std::uint32_t seed) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393U +
                      static_cast<std::uint32_t>(z) * 668265263U + seed * 1442695041U;
    h = (h ^ (h >> 13U)) * 1274126177U;
    h ^= (h >> 16U);
    return static_cast<float>(h & 0xFFFFU) / 65535.0f;
}

float SmoothNoise2D(float x, float z, std::uint32_t seed) {
    const int ix = static_cast<int>(std::floor(x));
    const int iz = static_cast<int>(std::floor(z));
    const float fx = x - static_cast<float>(ix);
    const float fz = z - static_cast<float>(iz);
    const float u = fx * fx * (3.0f - 2.0f * fx);
    const float v = fz * fz * (3.0f - 2.0f * fz);
    const float a = Hash2D(ix, iz, seed);
    const float b = Hash2D(ix + 1, iz, seed);
    const float c = Hash2D(ix, iz + 1, seed);
    const float d = Hash2D(ix + 1, iz + 1, seed);
    return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
}

float Fbm2D(float x, float z, std::uint32_t seed, int octaves) {
    float val = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        val += amp * SmoothNoise2D(x * freq, z * freq, seed + static_cast<std::uint32_t>(i * 97));
        freq *= 2.04f;
        amp *= 0.5f;
    }
    return val;
}

void AppendBox(forge::assets::MeshData& mesh,
               const forge::math::Vec3& center,
               const forge::math::Vec3& halfExt,
               const forge::math::Vec4& col) {
    struct Face {
        forge::math::Vec3 n;
        forge::math::Vec3 t;
        forge::math::Vec3 b;
        float shade;
    };
    const Face faces[6] = {
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, 0.94f},
        {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}, 0.88f},
        {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}, 0.90f},
        {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}, 0.86f},
        {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}, 1.00f},
        {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}, 0.70f},
    };
    for (int fi = 0; fi < 6; ++fi) {
        const auto& f = faces[fi];
        const std::uint32_t vb = static_cast<std::uint32_t>(mesh.vertices.size());
        const forge::math::Vec4 fc{col.r * f.shade, col.g * f.shade, col.b * f.shade, col.a};
        for (int vi = 0; vi < 4; ++vi) {
            const float sx = (vi == 1 || vi == 2) ? 1.0f : -1.0f;
            const float sy = (vi >= 2) ? 1.0f : -1.0f;
            const float u = (vi == 1 || vi == 2) ? 1.0f : 0.0f;
            const float v = (vi >= 2) ? 1.0f : 0.0f;
            forge::assets::Vertex vt;
            vt.position = center + (f.n + f.t * sx + f.b * sy) * halfExt;
            vt.normal = f.n;
            vt.uv = {u, v};
            vt.color = fc;
            mesh.vertices.push_back(vt);
        }
        mesh.indices.insert(mesh.indices.end(), {vb, vb + 1, vb + 2, vb, vb + 2, vb + 3});
    }
}

void AppendQuadCcw(forge::assets::MeshData& mesh,
                   const forge::math::Vec3& p0,
                   const forge::math::Vec3& p1,
                   const forge::math::Vec3& p2,
                   const forge::math::Vec3& p3,
                   const forge::math::Vec3& n,
                   const forge::math::Vec4& col) {
    const std::uint32_t vb = static_cast<std::uint32_t>(mesh.vertices.size());
    const forge::math::Vec3 pts[4] = {p0, p1, p2, p3};
    const forge::math::Vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int i = 0; i < 4; ++i) {
        forge::assets::Vertex vt;
        vt.position = pts[i];
        vt.normal = n;
        vt.uv = uvs[i];
        vt.color = col;
        mesh.vertices.push_back(vt);
    }
    mesh.indices.insert(mesh.indices.end(), {vb, vb + 1, vb + 2, vb, vb + 2, vb + 3});
}

} // namespace

const WeaponSpec& GetWeaponSpec(WeaponType t) {
    static constexpr std::array<WeaponSpec, 4> kSpecs = {{
        {WeaponType::Pistol, "Tactical Pistol", "PST", 20, 0.28f, 0.020f, 1, 12, 1.15f, 92.0f, 55.0f,
         {0.82f, 0.86f, 0.94f, 1.0f}},
        {WeaponType::Smg, "Viper SMG", "SMG", 13, 0.095f, 0.048f, 1, 30, 1.50f, 96.0f, 50.0f,
         {0.34f, 0.88f, 1.00f, 1.0f}},
        {WeaponType::Rifle, "Apex AR-15", "AR", 24, 0.145f, 0.018f, 1, 28, 1.75f, 118.0f, 88.0f,
         {1.00f, 0.72f, 0.24f, 1.0f}},
        {WeaponType::Shotgun, "Breacher SG", "SHG", 15, 0.68f, 0.115f, 6, 8, 1.95f, 78.0f, 28.0f,
         {1.00f, 0.38f, 0.34f, 1.0f}},
    }};
    const auto idx = static_cast<std::size_t>(t);
    return kSpecs[idx < kSpecs.size() ? idx : 0ULL];
}

bool ApexSaveData::SaveToDir(const std::filesystem::path& saveDir) const {
    forge::gameplay::SaveSystem saver(saveDir);
    nlohmann::json root;
    root["matchesPlayed"] = matchesPlayed;
    root["wins"] = wins;
    root["totalKills"] = totalKills;
    root["bestPlacement"] = bestPlacement;
    root["lastHostIp"] = lastHostIp;
    root["settings"] = {
        {"masterVolume", settings.masterVolume},
        {"musicVolume", settings.musicVolume},
        {"sfxVolume", settings.sfxVolume},
        {"lowPowerMode", settings.lowPowerMode},
    };
    return saver.SaveSlot("apex_drop", root);
}

ApexSaveData ApexSaveData::LoadFromDir(const std::filesystem::path& saveDir) {
    ApexSaveData out;
    forge::gameplay::SaveSystem saver(saveDir);
    auto loaded = saver.LoadSlot("apex_drop");
    if (!loaded.has_value()) {
        return out;
    }
    const auto& r = *loaded;
    out.matchesPlayed = std::max(0, r.value("matchesPlayed", 0));
    out.wins = std::max(0, r.value("wins", 0));
    out.totalKills = std::max(0, r.value("totalKills", 0));
    out.bestPlacement = std::clamp(r.value("bestPlacement", 16), 1, 16);
    out.lastHostIp = r.value("lastHostIp", std::string("127.0.0.1"));
    if (r.contains("settings") && r["settings"].is_object()) {
        const auto& s = r["settings"];
        out.settings.masterVolume = std::clamp(s.value("masterVolume", 0.85f), 0.0f, 1.0f);
        out.settings.musicVolume = std::clamp(s.value("musicVolume", 0.42f), 0.0f, 1.0f);
        out.settings.sfxVolume = std::clamp(s.value("sfxVolume", 0.88f), 0.0f, 1.0f);
        out.settings.lowPowerMode = s.value("lowPowerMode", false);
    }
    return out;
}

float EvaluateIslandHeight(float x, float z, std::uint32_t seed) {
    const float r = std::sqrt(x * x + z * z);
    const float radialMask = std::clamp(1.0f - std::pow(r / 84.0f, 2.4f), -0.35f, 1.0f);
    if (radialMask <= 0.0f) {
        return radialMask * 5.5f;
    }
    const float hills = Fbm2D(x * 0.022f + 12.0f, z * 0.022f - 7.0f, seed, 4);
    const float ridge =
        std::max(0.0f, 1.0f - std::sqrt((x - 28.0f) * (x - 28.0f) + (z + 24.0f) * (z + 24.0f)) / 30.0f);
    // Flatten slightly around center warehouse plaza
    const float centerDist = std::sqrt(x * x + z * z);
    const float plazaBlend = std::clamp((centerDist - 12.0f) / 14.0f, 0.18f, 1.0f);
    const float rawH = (1.6f + hills * 11.5f * plazaBlend + ridge * 7.5f) * std::pow(radialMask, 0.72f);
    return std::max(0.15f, rawH);
}

forge::math::Vec3 EvaluateIslandNormal(float x, float z, std::uint32_t seed) {
    constexpr float kEps = 0.65f;
    const float hL = EvaluateIslandHeight(x - kEps, z, seed);
    const float hR = EvaluateIslandHeight(x + kEps, z, seed);
    const float hD = EvaluateIslandHeight(x, z - kEps, seed);
    const float hU = EvaluateIslandHeight(x, z + kEps, seed);
    return glm::normalize(forge::math::Vec3(hL - hR, 2.0f * kEps, hD - hU));
}

forge::math::IVec2 WorldToNavCell(float x, float z) {
    const int gx =
        std::clamp(static_cast<int>(std::floor((x + kIslandHalfExtent) * 0.5f)), 0, kNavGridDim - 1);
    const int gz =
        std::clamp(static_cast<int>(std::floor((z + kIslandHalfExtent) * 0.5f)), 0, kNavGridDim - 1);
    return {gx, gz};
}

forge::math::Vec2 NavCellToWorld(const forge::math::IVec2& cell) {
    return {static_cast<float>(cell.x) * 2.0f - kIslandHalfExtent + 1.0f,
            static_cast<float>(cell.y) * 2.0f - kIslandHalfExtent + 1.0f};
}

IslandLayout BuildIslandLayout(std::uint32_t seed) {
    IslandLayout layout;
    layout.seed = seed;

    auto addObs = [&](float cx, float cz, float hx, float hz, float h, ObstacleKind k) {
        const float by = EvaluateIslandHeight(cx, cz, seed);
        layout.obstacles.push_back({cx, cz, hx, hz, by - 0.35f, h + 0.35f, k});
    };

    // Central Warehouse Hangar compound (open front/back 5m doors for firefights)
    addObs(-7.5f, 0.0f, 0.85f, 6.8f, 4.6f, ObstacleKind::WarehouseWall);
    addObs(7.5f, 0.0f, 0.85f, 6.8f, 4.6f, ObstacleKind::WarehouseWall);
    addObs(-4.8f, -6.5f, 2.2f, 0.85f, 4.2f, ObstacleKind::WarehouseWall);
    addObs(4.8f, -6.5f, 2.2f, 0.85f, 4.2f, ObstacleKind::WarehouseWall);
    addObs(-4.8f, 6.5f, 2.2f, 0.85f, 4.2f, ObstacleKind::WarehouseWall);
    addObs(4.8f, 6.5f, 2.2f, 0.85f, 4.2f, ObstacleKind::WarehouseWall);

    // 4 Cardinal Watchtower strongholds
    const forge::math::Vec2 towerCoords[4] = {
        {0.0f, -38.0f}, {38.0f, 4.0f}, {-40.0f, 6.0f}, {8.0f, 42.0f}};
    for (const auto& tc : towerCoords) {
        addObs(tc.x, tc.y, 1.9f, 1.9f, 6.2f, ObstacleKind::Watchtower);
    }

    // Scattered Shipping Crates for mid-range cover
    const forge::math::Vec3 crateCoords[18] = {
        {1.8f, -1.8f, 1.4f},   {-2.4f, 2.2f, 1.3f},   {14.0f, -12.0f, 1.6f},
        {-16.0f, -14.0f, 1.5f},{16.0f, 15.0f, 1.5f},  {-18.0f, 18.0f, 1.7f},
        {26.0f, -24.0f, 1.8f}, {-26.0f, -26.0f, 1.6f},{28.0f, 24.0f, 1.6f},
        {-28.0f, 28.0f, 1.7f}, {44.0f, -18.0f, 1.5f}, {-45.0f, -16.0f, 1.6f},
        {22.0f, -44.0f, 1.5f}, {-20.0f, -48.0f, 1.6f},{48.0f, 26.0f, 1.5f},
        {-48.0f, 30.0f, 1.6f}, {0.0f, 22.0f, 1.5f},    {0.0f, -20.0f, 1.5f}};
    for (const auto& cc : crateCoords) {
        addObs(cc.x, cc.y, cc.z, cc.z * 0.85f, 2.2f, ObstacleKind::Crate);
    }

    // Tropical Palm Groves outside buildings & shore rim
    for (int i = 0; i < 42; ++i) {
        const float angle = static_cast<float>(i) * 2.39996f;
        const float rad = 20.0f + Hash2D(i, 19, seed) * 44.0f;
        const float px = std::cos(angle) * rad;
        const float pz = std::sin(angle) * rad;
        const float py = EvaluateIslandHeight(px, pz, seed);
        if (py < 1.2f) continue;

        bool tooClose = false;
        for (const auto& obs : layout.obstacles) {
            if (std::abs(px - obs.cx) < obs.halfX + 3.2f &&
                std::abs(pz - obs.cz) < obs.halfZ + 3.2f) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) continue;
        layout.palmPositions.push_back({px, py, pz});
        addObs(px, pz, 0.42f, 0.42f, 5.4f, ObstacleKind::PalmTrunk);
    }

    // Populate 2m GridPathfinder walkability map
    for (int gz = 0; gz < kNavGridDim; ++gz) {
        for (int gx = 0; gx < kNavGridDim; ++gx) {
            const auto wp = NavCellToWorld({gx, gz});
            const float h = EvaluateIslandHeight(wp.x, wp.y, seed);
            bool blocked = (h < -0.6f); // Deep ocean unwalkable
            for (const auto& obs : layout.obstacles) {
                if (std::abs(wp.x - obs.cx) <= obs.halfX + 0.65f &&
                    std::abs(wp.y - obs.cz) <= obs.halfZ + 0.65f) {
                    blocked = true;
                    break;
                }
            }
            layout.pathfinder.SetBlocked(gx, gz, blocked);
        }
    }

    return layout;
}

forge::assets::MeshData BuildTerrainMesh(std::uint32_t seed) {
    forge::assets::MeshData mesh;
    constexpr int kRes = 96;
    const float span = kIslandHalfExtent * 2.0f;
    const float step = span / static_cast<float>(kRes);

    mesh.vertices.reserve(static_cast<std::size_t>((kRes + 1) * (kRes + 1)));
    for (int iz = 0; iz <= kRes; ++iz) {
        const float z = -kIslandHalfExtent + static_cast<float>(iz) * step;
        for (int ix = 0; ix <= kRes; ++ix) {
            const float x = -kIslandHalfExtent + static_cast<float>(ix) * step;
            const float h = EvaluateIslandHeight(x, z, seed);
            const auto n = EvaluateIslandNormal(x, z, seed);

            forge::math::Vec4 col{0.24f, 0.56f, 0.22f, 1.0f}; // Lush jungle grass
            if (h < 0.75f) {
                col = {0.82f, 0.74f, 0.50f, 1.0f}; // Warm tropical beach sand
            } else if (n.y < 0.80f || h > 8.6f) {
                col = {0.46f, 0.45f, 0.42f, 1.0f}; // Coastal limestone cliff rock
            } else if (h < 1.8f) {
                const float t = (h - 0.75f) / 1.05f;
                col = glm::mix(forge::math::Vec4(0.82f, 0.74f, 0.50f, 1.0f),
                               forge::math::Vec4(0.32f, 0.62f, 0.26f, 1.0f), t);
            }
            // Checker slight world variation
            const float grain = 0.92f + 0.14f * SmoothNoise2D(x * 0.25f, z * 0.25f, seed + 17U);

            forge::assets::Vertex vt;
            vt.position = {x, h, z};
            vt.normal = n;
            vt.uv = {x * 0.08f, z * 0.08f};
            vt.color = {col.r * grain, col.g * grain, col.b * grain, 1.0f};
            mesh.vertices.push_back(vt);
        }
    }

    mesh.indices.reserve(static_cast<std::size_t>(kRes * kRes * 6));
    const std::uint32_t rowStride = static_cast<std::uint32_t>(kRes + 1);
    for (int iz = 0; iz < kRes; ++iz) {
        for (int ix = 0; ix < kRes; ++ix) {
            const std::uint32_t i0 = static_cast<std::uint32_t>(iz) * rowStride +
                                     static_cast<std::uint32_t>(ix);
            const std::uint32_t i1 = i0 + 1U;
            const std::uint32_t i2 = i0 + rowStride;
            const std::uint32_t i3 = i2 + 1U;
            // CCW with +Y up (z grows forward from -90 to +90, cross(i2-i0, i1-i0) = (0,0,1)x(1,0,0) = +Y)
            mesh.indices.insert(mesh.indices.end(), {i0, i2, i1, i1, i2, i3});
        }
    }

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildWaterMesh() {
    forge::assets::MeshData mesh;
    const float ext = 160.0f;
    AppendQuadCcw(mesh, {-ext, kWaterLevel, -ext}, {-ext, kWaterLevel, ext},
                  {ext, kWaterLevel, ext}, {ext, kWaterLevel, -ext}, {0, 1, 0},
                  {0.08f, 0.44f, 0.72f, 0.88f});
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildStructuresMesh(const IslandLayout& layout) {
    forge::assets::MeshData mesh;
    for (std::size_t i = 0; i < layout.obstacles.size(); ++i) {
        const auto& obs = layout.obstacles[i];
        forge::math::Vec4 col{0.78f, 0.44f, 0.22f, 1.0f};
        if (obs.kind == ObstacleKind::WarehouseWall) {
            col = {0.58f, 0.62f, 0.66f, 1.0f};
            AppendBox(mesh, {obs.cx, obs.baseY + obs.height * 0.5f, obs.cz},
                      {obs.halfX, obs.height * 0.5f, obs.halfZ}, col);
        } else if (obs.kind == ObstacleKind::Watchtower) {
            // Tower base pillar + overhanging upper lookout roof deck
            AppendBox(mesh, {obs.cx, obs.baseY + obs.height * 0.5f, obs.cz},
                      {obs.halfX * 0.85f, obs.height * 0.5f, obs.halfZ * 0.85f},
                      {0.48f, 0.42f, 0.34f, 1.0f});
            AppendBox(mesh, {obs.cx, obs.baseY + obs.height + 0.25f, obs.cz},
                      {obs.halfX * 1.42f, 0.28f, obs.halfZ * 1.42f},
                      {0.76f, 0.32f, 0.24f, 1.0f});
        } else if (obs.kind == ObstacleKind::PalmTrunk) {
            AppendBox(mesh, {obs.cx, obs.baseY + obs.height * 0.5f, obs.cz},
                      {obs.halfX * 0.75f, obs.height * 0.5f, obs.halfZ * 0.75f},
                      {0.48f, 0.32f, 0.18f, 1.0f});
        } else {
            // Shipping crate alternating terracotta orange / olive / cobalt steel
            const std::size_t pat = i % 3ULL;
            if (pat == 1ULL) col = {0.28f, 0.46f, 0.32f, 1.0f};
            if (pat == 2ULL) col = {0.26f, 0.44f, 0.68f, 1.0f};
            AppendBox(mesh, {obs.cx, obs.baseY + obs.height * 0.5f, obs.cz},
                      {obs.halfX, obs.height * 0.5f, obs.halfZ}, col);
        }
    }
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildPalmFoliageMesh(const IslandLayout& layout, std::uint32_t seed) {
    forge::assets::MeshData mesh;
    for (std::size_t i = 0; i < layout.palmPositions.size(); ++i) {
        const auto& p = layout.palmPositions[i];
        const float topY = p.y + 5.2f;
        const forge::math::Vec4 leafCol{0.18f + 0.08f * Hash2D(static_cast<int>(i), 5, seed),
                                        0.62f, 0.22f, 1.0f};
        // Crown frond star overlapping layers
        AppendBox(mesh, {p.x, topY, p.z}, {2.1f, 0.24f, 0.72f}, leafCol);
        AppendBox(mesh, {p.x, topY + 0.14f, p.z}, {0.72f, 0.24f, 2.1f}, leafCol);
        AppendBox(mesh, {p.x, topY + 0.32f, p.z}, {1.35f, 0.28f, 1.35f},
                  {leafCol.r * 1.15f, leafCol.g * 1.12f, leafCol.b, 1.0f});
    }
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildTrooperMesh(const forge::math::Vec4& jerseyColor) {
    forge::assets::MeshData mesh;
    // Combat boots / legs
    AppendBox(mesh, {-0.14f, 0.40f, 0.0f}, {0.11f, 0.40f, 0.12f}, {0.16f, 0.18f, 0.22f, 1.0f});
    AppendBox(mesh, {0.14f, 0.40f, 0.0f}, {0.11f, 0.40f, 0.12f}, {0.16f, 0.18f, 0.22f, 1.0f});
    // Tactical torso & kevlar vest
    AppendBox(mesh, {0.0f, 1.08f, 0.0f}, {0.26f, 0.32f, 0.17f}, jerseyColor);
    // Helmet & neon visor facing +Z forward (or -Z forward; we align model forward -Z)
    AppendBox(mesh, {0.0f, 1.56f, 0.0f}, {0.17f, 0.18f, 0.17f}, {0.20f, 0.24f, 0.30f, 1.0f});
    AppendBox(mesh, {0.0f, 1.56f, -0.17f}, {0.14f, 0.06f, 0.03f}, {0.34f, 0.92f, 1.00f, 1.0f});
    // Rifle barrel extended forward along -Z
    AppendBox(mesh, {0.28f, 1.12f, -0.30f}, {0.06f, 0.07f, 0.38f}, {0.14f, 0.15f, 0.17f, 1.0f});
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildGliderMesh() {
    forge::assets::MeshData mesh;
    AppendBox(mesh, {0.0f, 2.35f, 0.0f}, {1.65f, 0.10f, 0.72f}, {1.00f, 0.56f, 0.14f, 1.0f});
    AppendBox(mesh, {0.0f, 2.42f, 0.0f}, {0.65f, 0.12f, 0.74f}, {0.18f, 0.20f, 0.26f, 1.0f});
    AppendBox(mesh, {-1.1f, 1.75f, 0.0f}, {0.03f, 0.62f, 0.03f}, {0.86f, 0.88f, 0.92f, 1.0f});
    AppendBox(mesh, {1.1f, 1.75f, 0.0f}, {0.03f, 0.62f, 0.03f}, {0.86f, 0.88f, 0.92f, 1.0f});
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildLootBeaconMesh(LootType type) {
    forge::assets::MeshData mesh;
    forge::math::Vec4 c{0.96f, 0.82f, 0.22f, 1.0f};
    if (type == LootType::WeaponSmg) c = {0.32f, 0.88f, 1.0f, 1.0f};
    if (type == LootType::WeaponRifle) c = {1.00f, 0.66f, 0.20f, 1.0f};
    if (type == LootType::WeaponShotgun) c = {1.00f, 0.36f, 0.30f, 1.0f};
    if (type == LootType::Vest) c = {0.36f, 0.62f, 1.00f, 1.0f};
    if (type == LootType::Medkit) c = {0.26f, 0.94f, 0.46f, 1.0f};
    // Rotating pickup crate + glowing thin spire
    AppendBox(mesh, {0.0f, 0.32f, 0.0f}, {0.34f, 0.24f, 0.34f}, c);
    AppendBox(mesh, {0.0f, 0.96f, 0.0f}, {0.06f, 0.68f, 0.06f}, {c.r, c.g, c.b, 0.95f});
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildStormWallMesh(std::uint32_t segments) {
    forge::assets::MeshData mesh;
    const float twoPi = 6.28318530718f;
    const forge::math::Vec4 stormCol{0.20f, 0.76f, 1.00f, 1.0f};
    const float heights[4] = {1.8f, 7.5f, 16.0f, 28.0f};

    for (std::uint32_t i = 0; i < segments; ++i) {
        const float a0 = (static_cast<float>(i) / static_cast<float>(segments)) * twoPi;
        const float a1 = (static_cast<float>(i + 1U) / static_cast<float>(segments)) * twoPi;
        const float x0 = std::cos(a0);
        const float z0 = std::sin(a0);
        const float x1 = std::cos(a1);
        const float z1 = std::sin(a1);
        const forge::math::Vec3 nOut = glm::normalize(forge::math::Vec3(x0 + x1, 0.0f, z0 + z1));

        // Glowing multi-tier ring bands around the circle (double-sided)
        for (float h : heights) {
            AppendQuadCcw(mesh, {x0, h, z0}, {x1, h, z1}, {x1, h + 0.85f, z1}, {x0, h + 0.85f, z0},
                          nOut, stormCol);
            AppendQuadCcw(mesh, {x1, h, z1}, {x0, h, z0}, {x0, h + 0.85f, z0}, {x1, h + 0.85f, z1},
                          -nOut, stormCol);
        }
        // Thin vertical electric energy ribs every 4th segment
        if ((i % 4U) == 0U) {
            const float am = a0 + 0.015f;
            const float xm = std::cos(am);
            const float zm = std::sin(am);
            AppendQuadCcw(mesh, {x0, -2.0f, z0}, {xm, -2.0f, zm}, {xm, 45.0f, zm}, {x0, 45.0f, z0},
                          nOut, stormCol);
            AppendQuadCcw(mesh, {xm, -2.0f, zm}, {x0, -2.0f, z0}, {x0, 45.0f, z0}, {xm, 45.0f, zm},
                          -nOut, stormCol);
        }
    }
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::PbrMaterialAsset CreateIslandMaterial() {
    forge::assets::PbrMaterialAsset mat;
    mat.metallic = 0.06f;
    mat.roughness = 0.84f;
    constexpr std::uint32_t kS = 128;
    forge::assets::TextureData tex;
    tex.width = kS;
    tex.height = kS;
    tex.rgbaPixels.resize(static_cast<std::size_t>(kS) * kS * 4ULL);
    for (std::uint32_t y = 0; y < kS; ++y) {
        for (std::uint32_t x = 0; x < kS; ++x) {
            const float n = Hash2D(static_cast<int>(x), static_cast<int>(y), 991U);
            const std::uint8_t shade = static_cast<std::uint8_t>(224.0f + n * 28.0f);
            const std::size_t idx = (static_cast<std::size_t>(y) * kS + x) * 4ULL;
            tex.rgbaPixels[idx + 0] = shade;
            tex.rgbaPixels[idx + 1] = shade;
            tex.rgbaPixels[idx + 2] = shade;
            tex.rgbaPixels[idx + 3] = 255;
        }
    }
    mat.albedoTex = std::move(tex);
    return mat;
}

forge::assets::PbrMaterialAsset CreateStormWallMaterial() {
    forge::assets::PbrMaterialAsset mat;
    mat.baseColor = {0.22f, 0.78f, 1.0f, 1.0f};
    mat.metallic = 0.1f;
    mat.roughness = 0.35f;
    mat.emissiveColor = {0.22f, 0.78f, 1.0f};
    return mat;
}

} // namespace apex_drop
