#include "hollowveil/HollowData.hpp"

#include "forge/gameplay/SaveSystem.hpp"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace hollowveil {

namespace {

void AppendQuad(forge::assets::MeshData& mesh,
                const forge::math::Vec3& p0,
                const forge::math::Vec3& p1,
                const forge::math::Vec3& p2,
                const forge::math::Vec3& p3,
                const forge::math::Vec3& normal,
                const forge::math::Vec4& color,
                const forge::math::Vec2& uv0 = {0.0f, 0.0f},
                const forge::math::Vec2& uv1 = {1.0f, 1.0f}) {
    const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());
    const forge::math::Vec3 n = glm::normalize(normal);

    auto makeV = [&](const forge::math::Vec3& p, const forge::math::Vec2& uv) {
        forge::assets::Vertex v;
        v.position = p;
        v.normal = n;
        v.uv = uv;
        v.color = color;
        return v;
    };

    mesh.vertices.push_back(makeV(p0, uv0));
    mesh.vertices.push_back(makeV(p1, {uv1.x, uv0.y}));
    mesh.vertices.push_back(makeV(p2, uv1));
    mesh.vertices.push_back(makeV(p3, {uv0.x, uv1.y}));

    const forge::math::Vec3 triN = glm::cross(p1 - p0, p2 - p0);
    if (glm::dot(triN, n) >= 0.0f) {
        mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    } else {
        mesh.indices.insert(mesh.indices.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
    }
}

void AppendBox(forge::assets::MeshData& mesh,
               const forge::math::Vec3& center,
               const forge::math::Vec3& halfExtents,
               const forge::math::Vec4& color,
               const forge::math::Vec2& uvScale = {1.0f, 1.0f}) {
    const forge::math::Vec3 normals[6] = {
        {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    const forge::math::Vec3 tangents[6] = {
        {1, 0, 0}, {-1, 0, 0}, {0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}};
    const forge::math::Vec3 bitangents[6] = {
        {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};

    for (int f = 0; f < 6; ++f) {
        const auto n = normals[f];
        const auto t = tangents[f];
        const auto b = bitangents[f];
        AppendQuad(mesh, center + (n - t - b) * halfExtents, center + (n + t - b) * halfExtents,
                   center + (n + t + b) * halfExtents, center + (n - t + b) * halfExtents, n,
                   color, {0.0f, 0.0f}, uvScale);
    }
}

void AppendSpikeCone(forge::assets::MeshData& mesh,
                     const forge::math::Vec3& baseCenter,
                     float halfW,
                     float height,
                     float halfD,
                     const forge::math::Vec4& col) {
    const forge::math::Vec3 apex{baseCenter.x, baseCenter.y + height, baseCenter.z};
    const forge::math::Vec3 b0{baseCenter.x - halfW, baseCenter.y, baseCenter.z + halfD};
    const forge::math::Vec3 b1{baseCenter.x + halfW, baseCenter.y, baseCenter.z + halfD};
    const forge::math::Vec3 b2{baseCenter.x + halfW, baseCenter.y, baseCenter.z - halfD};
    const forge::math::Vec3 b3{baseCenter.x - halfW, baseCenter.y, baseCenter.z - halfD};

    auto addTri = [&](const forge::math::Vec3& p0, const forge::math::Vec3& p1,
                      const forge::math::Vec3& p2) {
        const std::uint32_t idx = static_cast<std::uint32_t>(mesh.vertices.size());
        const forge::math::Vec3 n = glm::normalize(glm::cross(p1 - p0, p2 - p0));
        for (const auto& pt : {p0, p1, p2}) {
            forge::assets::Vertex v;
            v.position = pt;
            v.normal = n;
            v.color = col;
            mesh.vertices.push_back(v);
        }
        mesh.indices.insert(mesh.indices.end(), {idx, idx + 1, idx + 2});
    };

    addTri(b0, b1, apex);
    addTri(b1, b2, apex);
    addTri(b2, b3, apex);
    addTri(b3, b0, apex);
}

void FillRect(HollowTilemap& map, int x0, int y0, int x1, int y1, TileKind k) {
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            map.Set(x, y, k);
        }
    }
}

} // namespace

const std::array<CharmSpec, kNumCharms>& GetCharms() {
    static const std::array<CharmSpec, kNumCharms> kCharms{{
        {"Longblade", "+35% blade slash reach & pogo arc", 40, {0.35f, 0.90f, 1.0f, 1.0f}},
        {"Quickstrike", "Rapid blade slashes (0.17s cooldown)", 80, {0.98f, 0.80f, 0.24f, 1.0f}},
        {"Soul Catcher", "+50% Soul gathered per blade strike", 70, {0.48f, 0.96f, 0.62f, 1.0f}},
        {"Vanguard Shell", "Extended invulnerability & higher pogo", 110, {0.95f, 0.42f, 0.56f, 1.0f}},
    }};
    return kCharms;
}

const std::array<ZoneInfo, kNumZones>& GetZones() {
    static const std::array<ZoneInfo, kNumZones> kZones{{
        {"Ashen Crossroads", "Forgotten Pilgrim Ruins", 0, 35, {0.06f, 0.08f, 0.14f, 1.0f},
         {0.42f, 0.84f, 1.0f, 1.0f}},
        {"Fungal Grotto", "Bioluminescent Depths", 36, 72, {0.04f, 0.10f, 0.11f, 1.0f},
         {0.34f, 0.96f, 0.66f, 1.0f}},
        {"Luminous Cistern", "Subterranean Aqueduct", 73, 108, {0.05f, 0.08f, 0.18f, 1.0f},
         {0.58f, 0.72f, 1.0f, 1.0f}},
        {"Sanctum Vault", "Chamber of the Warden", 109, 143, {0.11f, 0.05f, 0.10f, 1.0f},
         {1.0f, 0.46f, 0.28f, 1.0f}},
    }};
    return kZones;
}

int ZoneForWorldX(float x) {
    const int tx = static_cast<int>(std::floor(x / kTileSize));
    const auto& z = GetZones();
    for (int i = 0; i < kNumZones; ++i) {
        const auto ui = static_cast<std::size_t>(i);
        if (tx >= z[ui].xMin && tx <= z[ui].xMax) {
            return i;
        }
    }
    return tx < 0 ? 0 : kNumZones - 1;
}

bool HollowSaveData::HasCharm(CharmId id) const {
    const auto idx = static_cast<std::size_t>(id);
    return unlockedCharms[idx] && equippedCharms[idx];
}

bool HollowSaveData::TryUnlockOrToggleCharm(int idx) {
    if (idx < 0 || idx >= kNumCharms) {
        return false;
    }
    const auto ui = static_cast<std::size_t>(idx);
    if (unlockedCharms[ui]) {
        equippedCharms[ui] = !equippedCharms[ui];
        return true;
    }
    const int cost = GetCharms()[ui].cost;
    if (shards < cost) {
        return false;
    }
    shards -= cost;
    unlockedCharms[ui] = true;
    equippedCharms[ui] = true;
    return true;
}

bool HollowSaveData::SaveToDir(const std::filesystem::path& saveDir) const {
    forge::gameplay::SaveSystem saver(saveDir);
    nlohmann::json root;
    root["shards"] = shards;
    root["maxMasks"] = maxMasks;
    root["benchZone"] = benchZone;
    root["unlockedWallJump"] = unlockedWallJump;
    root["unlockedDoubleJump"] = unlockedDoubleJump;
    root["bossDefeated"] = bossDefeated;
    root["bestClearSeconds"] = bestClearSeconds;
    root["unlockedCharms"] = unlockedCharms;
    root["equippedCharms"] = equippedCharms;
    root["settings"] = {
        {"masterVolume", settings.masterVolume},
        {"musicVolume", settings.musicVolume},
        {"sfxVolume", settings.sfxVolume},
        {"lowPowerMode", settings.lowPowerMode},
    };
    return saver.SaveSlot("hollowveil", root);
}

HollowSaveData HollowSaveData::LoadFromDir(const std::filesystem::path& saveDir) {
    HollowSaveData out;
    forge::gameplay::SaveSystem saver(saveDir);
    auto loaded = saver.LoadSlot("hollowveil");
    if (!loaded.has_value()) {
        return out;
    }
    const auto& r = *loaded;
    out.shards = std::max(0, r.value("shards", out.shards));
    out.maxMasks = std::clamp(r.value("maxMasks", out.maxMasks), 3, 8);
    out.benchZone = std::clamp(r.value("benchZone", 0), 0, kNumZones - 1);
    out.unlockedWallJump = r.value("unlockedWallJump", false);
    out.unlockedDoubleJump = r.value("unlockedDoubleJump", false);
    out.bossDefeated = r.value("bossDefeated", false);
    out.bestClearSeconds = std::max(0.0f, r.value("bestClearSeconds", 0.0f));
    if (r.contains("unlockedCharms") && r["unlockedCharms"].is_array()) {
        for (std::size_t i = 0;
             i < static_cast<std::size_t>(kNumCharms) && i < r["unlockedCharms"].size(); ++i) {
            out.unlockedCharms[i] = r["unlockedCharms"][i].get<bool>();
        }
    }
    out.unlockedCharms[0] = true;
    if (r.contains("equippedCharms") && r["equippedCharms"].is_array()) {
        for (std::size_t i = 0;
             i < static_cast<std::size_t>(kNumCharms) && i < r["equippedCharms"].size(); ++i) {
            out.equippedCharms[i] = r["equippedCharms"][i].get<bool>();
        }
    }
    if (r.contains("settings") && r["settings"].is_object()) {
        const auto& s = r["settings"];
        out.settings.masterVolume = std::clamp(s.value("masterVolume", 0.85f), 0.0f, 1.0f);
        out.settings.musicVolume = std::clamp(s.value("musicVolume", 0.55f), 0.0f, 1.0f);
        out.settings.sfxVolume = std::clamp(s.value("sfxVolume", 0.85f), 0.0f, 1.0f);
        out.settings.lowPowerMode = s.value("lowPowerMode", false);
    }
    return out;
}

HollowTilemap BuildHollowveilTilemap() {
    HollowTilemap m;
    // Outer cavern containment walls & roof
    FillRect(m, 0, 0, 0, kMapHeight - 1, TileKind::StoneBrick);
    FillRect(m, kMapWidth - 1, 0, kMapWidth - 1, kMapHeight - 1, TileKind::StoneBrick);
    FillRect(m, 0, kMapHeight - 2, kMapWidth - 1, kMapHeight - 1, TileKind::StoneBrick);
    FillRect(m, 0, 0, kMapWidth - 1, 2, TileKind::StoneBrick);

    // === Zone 0: Ashen Crossroads (x=1..35) ===
    FillRect(m, 1, 3, 35, 5, TileKind::StoneBrick); // surface at y=6
    FillRect(m, 14, 9, 18, 9, TileKind::OneWayPlatform);
    FillRect(m, 22, 12, 26, 12, TileKind::OneWayPlatform);
    FillRect(m, 27, 8, 30, 8, TileKind::StoneBrick);
    FillRect(m, 34, 15, 36, 37, TileKind::StoneBrick); // archway lintel with open passage y=6..14

    // === Zone 1: Fungal Grotto (x=36..72) ===
    FillRect(m, 36, 3, 72, 4, TileKind::MossyFloor); // surface at y=5
    // Spike pogo pit at x=47..53, plus stepping platforms overhead for dual routes
    FillRect(m, 47, 5, 53, 5, TileKind::Spike);
    FillRect(m, 47, 9, 53, 9, TileKind::OneWayPlatform);
    // Vertical relic shaft leading up to Mantis Claw pedestal (x=42..47, y=20)
    FillRect(m, 38, 9, 41, 9, TileKind::OneWayPlatform);
    FillRect(m, 43, 13, 46, 13, TileKind::OneWayPlatform);
    FillRect(m, 38, 17, 41, 17, TileKind::OneWayPlatform);
    FillRect(m, 41, 20, 47, 21, TileKind::MossyFloor); // Mantis Claw shelf (top y=22)
    // Wall-jump exit shaft from Fungal Grotto into Luminous Cistern
    FillRect(m, 64, 5, 66, 8, TileKind::MossyFloor);
    FillRect(m, 68, 5, 72, 11, TileKind::MossyFloor);
    FillRect(m, 65, 13, 66, 26, TileKind::CrystalWall); // Chimney wall
    FillRect(m, 71, 16, 73, 37, TileKind::CrystalWall); // Ceiling divider above x=72 gate

    // === Zone 2: Luminous Cistern (x=73..108) ===
    FillRect(m, 73, 3, 108, 9, TileKind::StoneBrick); // surface at y=10 (actually 10, drop from 12)
    FillRect(m, 74, 11, 76, 11, TileKind::OneWayPlatform);
    // Aqueduct bridge & pogo hazard
    FillRect(m, 82, 10, 85, 10, TileKind::Spike);
    FillRect(m, 81, 14, 86, 14, TileKind::OneWayPlatform);
    // Vertical shaft to Monarch Wings relic balcony (x=86..94, y=22)
    FillRect(m, 77, 15, 78, 28, TileKind::CrystalWall);
    FillRect(m, 82, 18, 83, 28, TileKind::CrystalWall);
    FillRect(m, 84, 21, 93, 22, TileKind::CrystalWall); // Monarch Wings balcony (top y=23)
    FillRect(m, 95, 16, 98, 16, TileKind::OneWayPlatform);
    // Safe bench #2 terrace at x=99..106, y=10
    FillRect(m, 107, 18, 110, 37, TileKind::StoneBrick); // Sanctum archway header

    // === Zone 3: Sanctum Vault (x=109..142) ===
    FillRect(m, 109, 3, 142, 7, TileKind::StoneBrick); // Boss arena floor surface at y=8
    FillRect(m, 115, 12, 119, 12, TileKind::OneWayPlatform);
    FillRect(m, 124, 15, 128, 15, TileKind::OneWayPlatform);
    FillRect(m, 133, 12, 137, 12, TileKind::OneWayPlatform);
    FillRect(m, 109, 8, 109, 17, TileKind::BossGate);

    return m;
}

forge::assets::MeshData BuildTilemapGeometry(const HollowTilemap& map, bool includeBossGate) {
    forge::assets::MeshData mesh;

    for (int y = 0; y < map.height; ++y) {
        for (int x = 0; x < map.width; ++x) {
            const TileKind t = map.At(x, y);
            if (t == TileKind::Empty || (t == TileKind::BossGate && !includeBossGate)) {
                continue;
            }
            const float cx = (static_cast<float>(x) + 0.5f) * kTileSize;
            const float cy = (static_cast<float>(y) + 0.5f) * kTileSize;

            if (t == TileKind::Spike) {
                AppendSpikeCone(mesh, {cx - 0.22f, static_cast<float>(y) * kTileSize, 0.0f}, 0.20f,
                                0.88f, 0.30f, {0.72f, 0.78f, 0.88f, 1.0f});
                AppendSpikeCone(mesh, {cx + 0.22f, static_cast<float>(y) * kTileSize, 0.0f}, 0.20f,
                                0.88f, 0.30f, {0.66f, 0.72f, 0.84f, 1.0f});
                continue;
            }
            if (t == TileKind::OneWayPlatform) {
                AppendBox(mesh, {cx, static_cast<float>(y) + 0.84f, 0.0f}, {0.50f, 0.16f, 0.65f},
                          {0.34f, 0.42f, 0.48f, 1.0f}, {1.0f, 0.35f});
                continue;
            }

            forge::math::Vec4 col{0.24f, 0.27f, 0.34f, 1.0f};
            if (t == TileKind::MossyFloor) {
                col = {0.16f, 0.34f, 0.28f, 1.0f};
            } else if (t == TileKind::CrystalWall) {
                col = {0.20f, 0.34f, 0.54f, 1.0f};
            } else if (t == TileKind::BossGate) {
                col = {0.58f, 0.22f, 0.26f, 1.0f};
            }

            // Slightly darken deep interior stone vs exposed top/edge tiles
            const bool topExposed = (map.At(x, y + 1) == TileKind::Empty ||
                                     map.At(x, y + 1) == TileKind::OneWayPlatform ||
                                     map.At(x, y + 1) == TileKind::Spike);
            if (!topExposed && t != TileKind::BossGate) {
                col *= 0.72f;
                col.a = 1.0f;
            }

            // Skip completely occluded hidden faces for fast 60 FPS vertex count
            const bool visL = (map.At(x - 1, y) == TileKind::Empty ||
                               map.At(x - 1, y) == TileKind::OneWayPlatform ||
                               map.At(x - 1, y) == TileKind::Spike);
            const bool visR = (map.At(x + 1, y) == TileKind::Empty ||
                               map.At(x + 1, y) == TileKind::OneWayPlatform ||
                               map.At(x + 1, y) == TileKind::Spike);
            const bool visU = (map.At(x, y + 1) == TileKind::Empty ||
                               map.At(x, y + 1) == TileKind::OneWayPlatform ||
                               map.At(x, y + 1) == TileKind::Spike);
            const bool visD = (map.At(x, y - 1) == TileKind::Empty ||
                               map.At(x, y - 1) == TileKind::OneWayPlatform ||
                               map.At(x, y - 1) == TileKind::Spike);

            if (!visL && !visR && !visU && !visD && t != TileKind::BossGate) {
                // Only emit front bevel quad for interior cavern fill so tilemap looks solid
                AppendQuad(mesh, {cx - 0.5f, cy - 0.5f, 0.85f}, {cx + 0.5f, cy - 0.5f, 0.85f},
                           {cx + 0.5f, cy + 0.5f, 0.85f}, {cx - 0.5f, cy + 0.5f, 0.85f},
                           {0.0f, 0.0f, 1.0f}, col);
                continue;
            }
            AppendBox(mesh, {cx, cy, 0.0f}, {0.50f, 0.50f, 0.85f}, col);
        }
    }

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildParallaxCavernMesh() {
    forge::assets::MeshData mesh;
    // Deep textured backwall slab + gothic pillar silhouettes across whole 144m cavern
    const forge::math::Vec4 wallBack{0.08f, 0.10f, 0.16f, 1.0f};
    AppendQuad(mesh, {0.0f, 0.0f, -2.8f}, {144.0f, 0.0f, -2.8f}, {144.0f, 40.0f, -2.8f},
               {0.0f, 40.0f, -2.8f}, {0.0f, 0.0f, 1.0f}, wallBack, {0.0f, 0.0f}, {24.0f, 8.0f});

    for (int i = 0; i < 24; ++i) {
        const float px = 3.0f + static_cast<float>(i) * 6.0f;
        const forge::math::Vec4 pilCol =
            (i >= 18) ? forge::math::Vec4(0.18f, 0.11f, 0.16f, 1.0f)
                      : ((i >= 6 && i < 12) ? forge::math::Vec4(0.10f, 0.18f, 0.16f, 1.0f)
                                            : forge::math::Vec4(0.12f, 0.14f, 0.22f, 1.0f));
        AppendBox(mesh, {px, 20.0f, -1.9f}, {0.75f, 20.0f, 0.45f}, pilCol);
        // Arch ribs overhead
        AppendBox(mesh, {px + 3.0f, 34.0f, -1.8f}, {3.0f, 1.1f, 0.40f}, pilCol * 0.9f);
    }

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildKnightMesh() {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 shellWhite{0.94f, 0.94f, 0.96f, 1.0f};
    const forge::math::Vec4 voidBlack{0.05f, 0.06f, 0.09f, 1.0f};
    const forge::math::Vec4 cloakBlue{0.18f, 0.24f, 0.40f, 1.0f};
    const forge::math::Vec4 nailSteel{0.78f, 0.86f, 0.96f, 1.0f};

    // Cloak torso + flowing hem (local origin at feet y=0, total height ~1.45m)
    AppendBox(mesh, {0.0f, 0.46f, 0.0f}, {0.26f, 0.36f, 0.20f}, cloakBlue);
    AppendBox(mesh, {-0.10f, 0.16f, 0.0f}, {0.10f, 0.16f, 0.10f}, voidBlack);
    AppendBox(mesh, {0.10f, 0.16f, 0.0f}, {0.10f, 0.16f, 0.10f}, voidBlack);

    // Iconic pale horned mask + hollow void eyes facing +X
    AppendBox(mesh, {0.0f, 1.02f, 0.0f}, {0.26f, 0.24f, 0.24f}, shellWhite);
    AppendBox(mesh, {-0.14f, 1.38f, 0.0f}, {0.07f, 0.18f, 0.07f}, shellWhite);
    AppendBox(mesh, {0.14f, 1.38f, 0.0f}, {0.07f, 0.18f, 0.07f}, shellWhite);
    AppendBox(mesh, {0.16f, 1.00f, 0.10f}, {0.12f, 0.07f, 0.06f}, voidBlack);
    AppendBox(mesh, {0.16f, 1.00f, -0.10f}, {0.12f, 0.07f, 0.06f}, voidBlack);

    // Pure Nail blade carried at side (+X)
    AppendBox(mesh, {0.36f, 0.52f, 0.18f}, {0.26f, 0.04f, 0.04f}, nailSteel);

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildEnemyMesh(int kind) {
    forge::assets::MeshData mesh;
    if (kind == 0) {
        // Crawler Beetle: domed dark carapace + pale horn + cyan spores
        AppendBox(mesh, {0.0f, 0.32f, 0.0f}, {0.42f, 0.26f, 0.34f}, {0.16f, 0.22f, 0.34f, 1.0f});
        AppendBox(mesh, {0.0f, 0.56f, 0.0f}, {0.30f, 0.12f, 0.24f}, {0.82f, 0.88f, 0.94f, 1.0f});
        AppendBox(mesh, {0.32f, 0.42f, 0.0f}, {0.12f, 0.08f, 0.12f}, {0.96f, 0.48f, 0.16f, 1.0f});
    } else if (kind == 1) {
        // Winged Buzzer: hovered glowing wasp body + translucent wings
        AppendBox(mesh, {0.0f, 0.0f, 0.0f}, {0.30f, 0.26f, 0.26f}, {0.22f, 0.72f, 0.54f, 1.0f});
        AppendBox(mesh, {0.0f, 0.32f, 0.16f}, {0.24f, 0.12f, 0.04f}, {0.72f, 0.96f, 0.90f, 1.0f});
        AppendBox(mesh, {0.0f, 0.32f, -0.16f}, {0.24f, 0.12f, 0.04f}, {0.72f, 0.96f, 0.90f, 1.0f});
        AppendBox(mesh, {0.24f, -0.02f, 0.0f}, {0.12f, 0.07f, 0.12f}, {0.98f, 0.74f, 0.18f, 1.0f});
    } else if (kind == 2) {
        // Armored Sentinel Knight
        AppendBox(mesh, {0.0f, 0.80f, 0.0f}, {0.46f, 0.75f, 0.38f}, {0.28f, 0.34f, 0.46f, 1.0f});
        AppendBox(mesh, {0.0f, 1.65f, 0.0f}, {0.32f, 0.30f, 0.30f}, {0.88f, 0.88f, 0.94f, 1.0f});
        AppendBox(mesh, {0.48f, 0.95f, 0.22f}, {0.55f, 0.10f, 0.08f}, {0.96f, 0.62f, 0.22f, 1.0f});
    } else {
        // Warden of Hollowveil (Boss): imposing crowned crimson-bronze armor + giant nail
        AppendBox(mesh, {0.0f, 1.15f, 0.0f}, {0.72f, 1.05f, 0.52f}, {0.36f, 0.12f, 0.20f, 1.0f});
        AppendBox(mesh, {0.0f, 2.38f, 0.0f}, {0.44f, 0.36f, 0.36f}, {0.95f, 0.92f, 0.88f, 1.0f});
        AppendBox(mesh, {-0.32f, 2.95f, 0.0f}, {0.10f, 0.36f, 0.10f}, {0.95f, 0.72f, 0.24f, 1.0f});
        AppendBox(mesh, {0.32f, 2.95f, 0.0f}, {0.10f, 0.36f, 0.10f}, {0.95f, 0.72f, 0.24f, 1.0f});
        AppendBox(mesh, {0.95f, 1.25f, 0.25f}, {0.95f, 0.14f, 0.08f}, {0.96f, 0.82f, 0.46f, 1.0f});
    }

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildSlashArcMesh() {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 outer{0.72f, 0.96f, 1.0f, 1.0f};
    const forge::math::Vec4 inner{0.25f, 0.72f, 0.98f, 1.0f};
    constexpr int kSegs = 10;
    for (int i = 0; i < kSegs; ++i) {
        const float a0 = -1.15f + 2.30f * static_cast<float>(i) / static_cast<float>(kSegs);
        const float a1 = -1.15f + 2.30f * static_cast<float>(i + 1) / static_cast<float>(kSegs);
        const float rIn = 0.65f;
        const float rOut = 1.48f;
        AppendQuad(mesh, {std::cos(a0) * rIn, std::sin(a0) * rIn, 0.22f},
                   {std::cos(a0) * rOut, std::sin(a0) * rOut, 0.22f},
                   {std::cos(a1) * rOut, std::sin(a1) * rOut, 0.22f},
                   {std::cos(a1) * rIn, std::sin(a1) * rIn, 0.22f}, {0.0f, 0.0f, 1.0f}, outer);
        AppendQuad(mesh, {std::cos(a0) * rIn * 0.7f, std::sin(a0) * rIn * 0.7f, 0.20f},
                   {std::cos(a0) * rIn, std::sin(a0) * rIn, 0.20f},
                   {std::cos(a1) * rIn, std::sin(a1) * rIn, 0.20f},
                   {std::cos(a1) * rIn * 0.7f, std::sin(a1) * rIn * 0.7f, 0.20f},
                   {0.0f, 0.0f, 1.0f}, inner);
    }
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildBenchMesh() {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 iron{0.20f, 0.24f, 0.30f, 1.0f};
    const forge::math::Vec4 lantern{1.0f, 0.78f, 0.28f, 1.0f};
    AppendBox(mesh, {0.0f, 0.32f, 0.0f}, {0.90f, 0.08f, 0.36f}, iron);
    AppendBox(mesh, {-0.75f, 0.52f, -0.26f}, {0.10f, 0.52f, 0.08f}, iron);
    AppendBox(mesh, {0.75f, 0.52f, -0.26f}, {0.10f, 0.52f, 0.08f}, iron);
    AppendBox(mesh, {0.0f, 0.72f, -0.26f}, {0.82f, 0.16f, 0.06f}, iron);
    // Warm sanctuary lamppost beside bench
    AppendBox(mesh, {1.15f, 1.10f, -0.22f}, {0.06f, 1.10f, 0.06f}, iron);
    AppendBox(mesh, {1.15f, 2.24f, -0.22f}, {0.16f, 0.20f, 0.16f}, lantern);
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildRelicPedestalMesh(const forge::math::Vec4& crystalCol) {
    forge::assets::MeshData mesh;
    AppendBox(mesh, {0.0f, 0.42f, 0.0f}, {0.58f, 0.42f, 0.45f}, {0.22f, 0.26f, 0.34f, 1.0f});
    AppendBox(mesh, {0.0f, 1.25f, 0.0f}, {0.22f, 0.38f, 0.22f}, crystalCol);
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildOrbMesh(const forge::math::Vec4& col, float radius) {
    forge::assets::MeshData mesh;
    AppendBox(mesh, {0.0f, 0.0f, 0.0f}, {radius, radius, radius}, col);
    AppendBox(mesh, {0.0f, 0.0f, 0.0f}, {radius * 0.65f, radius * 1.22f, radius * 0.65f}, col);
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::PbrMaterialAsset CreateCavernMaterial() {
    forge::assets::PbrMaterialAsset mat;
    mat.metallic = 0.08f;
    mat.roughness = 0.78f;

    constexpr std::uint32_t kS = 256;
    forge::assets::TextureData albedo;
    albedo.width = kS;
    albedo.height = kS;
    albedo.rgbaPixels.resize(static_cast<std::size_t>(kS) * kS * 4ULL);

    forge::assets::TextureData normal;
    normal.width = kS;
    normal.height = kS;
    normal.rgbaPixels.resize(static_cast<std::size_t>(kS) * kS * 4ULL);

    for (std::uint32_t y = 0; y < kS; ++y) {
        for (std::uint32_t x = 0; x < kS; ++x) {
            const std::size_t idx = (static_cast<std::size_t>(y) * kS + x) * 4ULL;
            const std::uint32_t h = (x * 73856093U ^ y * 19349663U) & 31U;
            const bool mortarH = (y % 64U) < 3U;
            const bool mortarV = (((x + ((y / 64U) % 2U) * 64U) % 128U) < 3U);
            const std::uint8_t base =
                (mortarH || mortarV) ? static_cast<std::uint8_t>(148U)
                                     : static_cast<std::uint8_t>(214U + (h & 31U));

            albedo.rgbaPixels[idx + 0] = base;
            albedo.rgbaPixels[idx + 1] = base;
            albedo.rgbaPixels[idx + 2] = static_cast<std::uint8_t>(std::min<int>(255, base + 8));
            albedo.rgbaPixels[idx + 3] = 255;

            const std::uint8_t nx = mortarV ? static_cast<std::uint8_t>(105U)
                                            : static_cast<std::uint8_t>(128U);
            const std::uint8_t ny = mortarH ? static_cast<std::uint8_t>(105U)
                                            : static_cast<std::uint8_t>(128U);
            normal.rgbaPixels[idx + 0] = nx;
            normal.rgbaPixels[idx + 1] = ny;
            normal.rgbaPixels[idx + 2] = 250;
            normal.rgbaPixels[idx + 3] = 255;
        }
    }
    mat.albedoTex = std::move(albedo);
    mat.normalTex = std::move(normal);
    return mat;
}

} // namespace hollowveil
