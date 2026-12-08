#include "metro_dash/DashData.hpp"

#include "forge/gameplay/SaveSystem.hpp"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace metro_dash {

namespace {

constexpr float kTwoPi = 6.28318530718f;

void AppendQuad(forge::assets::MeshData& mesh,
                const forge::math::Vec3& p0,
                const forge::math::Vec3& p1,
                const forge::math::Vec3& p2,
                const forge::math::Vec3& p3,
                const forge::math::Vec3& normal,
                const forge::math::Vec4& color,
                int jointIndex = -1,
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
        if (jointIndex >= 0) {
            v.joints = {jointIndex, 0, 0, 0};
            v.weights = {1.0f, 0.0f, 0.0f, 0.0f};
        }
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
               int jointIndex = -1,
               float rotX = 0.0f,
               const forge::math::Vec2& uvScale = {1.0f, 1.0f}) {
    const float c = std::cos(rotX);
    const float s = std::sin(rotX);
    auto xform = [&](const forge::math::Vec3& v) -> forge::math::Vec3 {
        return center + forge::math::Vec3(v.x, v.y * c - v.z * s, v.y * s + v.z * c);
    };
    auto rotDir = [&](const forge::math::Vec3& v) -> forge::math::Vec3 {
        return {v.x, v.y * c - v.z * s, v.y * s + v.z * c};
    };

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
        AppendQuad(mesh, xform((n - t - b) * halfExtents), xform((n + t - b) * halfExtents),
                   xform((n + t + b) * halfExtents), xform((n - t + b) * halfExtents),
                   rotDir(n), color, jointIndex, {0.0f, 0.0f}, uvScale);
    }
}

void AppendCylinderZ(forge::assets::MeshData& mesh,
                     const forge::math::Vec3& center,
                     float radius,
                     float depth,
                     int slices,
                     const forge::math::Vec4& color,
                     int jointIndex = -1) {
    const float hz = depth * 0.5f;
    const float zF = center.z + hz;
    const float zB = center.z - hz;

    for (int i = 0; i < slices; ++i) {
        const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(slices);
        const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(slices);
        const float x0 = center.x + std::cos(a0) * radius;
        const float y0 = center.y + std::sin(a0) * radius;
        const float x1 = center.x + std::cos(a1) * radius;
        const float y1 = center.y + std::sin(a1) * radius;
        const float am = 0.5f * (a0 + a1);
        const forge::math::Vec3 outN(std::cos(am), std::sin(am), 0.0f);

        AppendQuad(mesh, {x0, y0, zB}, {x1, y1, zB}, {x1, y1, zF}, {x0, y0, zF}, outN, color,
                   jointIndex);

        auto addCap = [&](float zPos, const forge::math::Vec3& n, bool ccwFlip) {
            const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());
            auto mk = [&](float px, float py) {
                forge::assets::Vertex v;
                v.position = {px, py, zPos};
                v.normal = n;
                v.color = color;
                v.uv = {0.5f, 0.5f};
                if (jointIndex >= 0) {
                    v.joints = {jointIndex, 0, 0, 0};
                    v.weights = {1.0f, 0.0f, 0.0f, 0.0f};
                }
                return v;
            };
            mesh.vertices.push_back(mk(center.x, center.y));
            if (ccwFlip) {
                mesh.vertices.push_back(mk(x1, y1));
                mesh.vertices.push_back(mk(x0, y0));
            } else {
                mesh.vertices.push_back(mk(x0, y0));
                mesh.vertices.push_back(mk(x1, y1));
            }
            mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2});
        };
        addCap(zF, {0, 0, 1}, false);
        addCap(zB, {0, 0, -1}, true);
    }
}

std::uint32_t Hash2D(int x, int y, std::uint32_t seed) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393U +
                      static_cast<std::uint32_t>(y) * 668265263U + seed * 1442695041U;
    h = (h ^ (h >> 13U)) * 1274126177U;
    return h ^ (h >> 16U);
}

} // namespace

const std::array<CharacterSpec, kNumCharacters>& GetCharacters() {
    static const std::array<CharacterSpec, kNumCharacters> kChars = {{
        {
            "alex",
            "Alex",
            "Track Sprinter | Crimson hoodie & cyan cap",
            0,
            {0.82f, 0.14f, 0.08f, 1.0f},
            {0.12f, 0.80f, 0.96f, 1.0f},
            {0.08f, 0.10f, 0.16f, 1.0f},
            {0.96f, 0.54f, 0.08f, 1.0f},
        },
        {
            "nova",
            "Nova",
            "Neon Dash | Electric teal & lime trim",
            600,
            {0.06f, 0.64f, 0.72f, 1.0f},
            {0.82f, 0.96f, 0.16f, 1.0f},
            {0.06f, 0.09f, 0.13f, 1.0f},
            {0.12f, 0.88f, 0.98f, 1.0f},
        },
        {
            "volt",
            "Volt",
            "Cyber Courier | Cobalt jacket & orange visor",
            1400,
            {0.10f, 0.28f, 0.84f, 1.0f},
            {0.98f, 0.46f, 0.06f, 1.0f},
            {0.07f, 0.08f, 0.12f, 1.0f},
            {0.98f, 0.22f, 0.52f, 1.0f},
        },
        {
            "auric",
            "Auric",
            "Grand Champion | Gold armor & obsidian trim",
            2600,
            {0.92f, 0.72f, 0.12f, 1.0f},
            {0.14f, 0.16f, 0.20f, 1.0f},
            {0.10f, 0.10f, 0.12f, 1.0f},
            {0.98f, 0.82f, 0.18f, 1.0f},
        },
    }};
    return kChars;
}

int DashSaveData::PowerupLevel(PowerupType type) const {
    const auto idx = static_cast<std::size_t>(std::clamp(static_cast<int>(type), 0, kNumPowerups - 1));
    return std::clamp(powerupLevels[idx], 1, kMaxPowerupLevel);
}

int DashSaveData::NextUpgradeCost(PowerupType type) const {
    const int lv = PowerupLevel(type);
    if (lv >= kMaxPowerupLevel) {
        return 0;
    }
    return 200 * lv * lv;
}

float DashSaveData::PowerupDuration(PowerupType type) const {
    const int lv = PowerupLevel(type);
    const float base = (type == PowerupType::Jetpack)
                           ? 6.5f
                           : (type == PowerupType::Multiplier ? 10.0f : 8.0f);
    return base + 1.8f * static_cast<float>(lv - 1);
}

bool DashSaveData::TryUpgradePowerup(PowerupType type) {
    const auto idx = static_cast<std::size_t>(std::clamp(static_cast<int>(type), 0, kNumPowerups - 1));
    const int cost = NextUpgradeCost(type);
    if (cost <= 0 || coins < cost) {
        return false;
    }
    coins -= cost;
    powerupLevels[idx] += 1;
    return true;
}

bool DashSaveData::TryUnlockCharacter(int idx) {
    if (idx < 0 || idx >= kNumCharacters) {
        return false;
    }
    const auto ui = static_cast<std::size_t>(idx);
    if (unlockedCharacters[ui]) {
        selectedCharacter = idx;
        return true;
    }
    const int cost = GetCharacters()[ui].unlockCost;
    if (coins < cost) {
        return false;
    }
    coins -= cost;
    unlockedCharacters[ui] = true;
    selectedCharacter = idx;
    return true;
}

bool DashSaveData::TryBuyHoverboard(int cost) {
    if (coins < cost || hoverboards >= 99) {
        return false;
    }
    coins -= cost;
    hoverboards += 1;
    return true;
}

bool DashSaveData::SaveToDir(const std::filesystem::path& saveDir) const {
    forge::gameplay::SaveSystem saver(saveDir);
    nlohmann::json root;
    root["coins"] = coins;
    root["highScore"] = highScore;
    root["bestDistance"] = bestDistance;
    root["hoverboards"] = hoverboards;
    root["selectedCharacter"] = selectedCharacter;
    root["unlockedCharacters"] = unlockedCharacters;
    root["powerupLevels"] = powerupLevels;
    root["settings"] = {
        {"masterVolume", settings.masterVolume},
        {"musicVolume", settings.musicVolume},
        {"sfxVolume", settings.sfxVolume},
        {"lowPowerMode", settings.lowPowerMode},
    };
    return saver.SaveSlot("metro_dash", root);
}

DashSaveData DashSaveData::LoadFromDir(const std::filesystem::path& saveDir) {
    DashSaveData out;
    forge::gameplay::SaveSystem saver(saveDir);
    auto loaded = saver.LoadSlot("metro_dash");
    if (!loaded.has_value()) {
        return out;
    }
    const auto& r = *loaded;
    out.coins = r.value("coins", out.coins);
    out.highScore = r.value("highScore", out.highScore);
    out.bestDistance = std::max(0.0f, r.value("bestDistance", 0.0f));
    out.hoverboards = std::clamp(r.value("hoverboards", out.hoverboards), 0, 99);
    out.selectedCharacter = std::clamp(r.value("selectedCharacter", 0), 0, kNumCharacters - 1);
    if (r.contains("unlockedCharacters") && r["unlockedCharacters"].is_array()) {
        for (std::size_t i = 0;
             i < static_cast<std::size_t>(kNumCharacters) && i < r["unlockedCharacters"].size();
             ++i) {
            out.unlockedCharacters[i] = r["unlockedCharacters"][i].get<bool>();
        }
    }
    out.unlockedCharacters[0] = true;
    if (r.contains("powerupLevels") && r["powerupLevels"].is_array()) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(kNumPowerups) && i < r["powerupLevels"].size(); ++i) {
            out.powerupLevels[i] = std::clamp(r["powerupLevels"][i].get<int>(), 1, kMaxPowerupLevel);
        }
    }
    if (r.contains("settings") && r["settings"].is_object()) {
        const auto& s = r["settings"];
        out.settings.masterVolume = std::clamp(s.value("masterVolume", 0.85f), 0.0f, 1.0f);
        out.settings.musicVolume = std::clamp(s.value("musicVolume", 0.50f), 0.0f, 1.0f);
        out.settings.sfxVolume = std::clamp(s.value("sfxVolume", 0.85f), 0.0f, 1.0f);
        out.settings.lowPowerMode = s.value("lowPowerMode", false);
    }
    return out;
}

forge::assets::MeshData BuildTrackSegmentMesh(float lengthZ) {
    forge::assets::MeshData mesh;
    const float hz = lengthZ * 0.5f;
    const forge::math::Vec4 ballast{0.10f, 0.10f, 0.11f, 1.0f};
    const forge::math::Vec4 platformCol{0.18f, 0.20f, 0.24f, 1.0f};
    const forge::math::Vec4 safetyStripe{0.88f, 0.68f, 0.08f, 1.0f};
    const forge::math::Vec4 wallBrick{0.22f, 0.13f, 0.11f, 1.0f};
    const forge::math::Vec4 steelRail{0.46f, 0.50f, 0.56f, 1.0f};
    const forge::math::Vec4 woodTie{0.13f, 0.08f, 0.045f, 1.0f};

    // Gravel roadbed spanning all 3 lanes (z in [-lengthZ, 0] centered at z = -hz)
    AppendQuad(mesh, {-5.2f, 0.0f, 0.0f}, {5.2f, 0.0f, 0.0f}, {5.2f, 0.0f, -lengthZ},
               {-5.2f, 0.0f, -lengthZ}, {0, 1, 0}, ballast, -1, {0.0f, 0.0f}, {4.0f, 8.0f});

    // Side concrete transit platforms + yellow safety edge curbs + trackside brick walls
    for (int side = -1; side <= 1; side += 2) {
        const float sx = static_cast<float>(side);
        AppendBox(mesh, {sx * 6.5f, 0.35f, -hz}, {1.6f, 0.35f, hz}, platformCol);
        AppendBox(mesh, {sx * 5.05f, 0.72f, -hz}, {0.16f, 0.05f, hz}, safetyStripe);
        AppendBox(mesh, {sx * 8.4f, 2.2f, -hz}, {0.45f, 2.2f, hz}, wallBrick);

        // Procedural city skyline towers outside the corridor walls (0 extra draw calls)
        constexpr float kTowerH[3] = {10.5f, 15.8f, 12.2f};
        constexpr float kTowerW[3] = {3.2f, 4.0f, 3.4f};
        for (int b = 0; b < 3; ++b) {
            const int hIdx = (side > 0) ? b : ((b + 1) % 3);
            const float bh = kTowerH[hIdx];
            const float bw = kTowerW[hIdx];
            const float bx = sx * (13.6f + static_cast<float>((b + (side > 0 ? 0 : 1)) % 2) * 2.4f);
            const float bz = -4.8f - static_cast<float>(b) * (lengthZ / 3.0f);
            const forge::math::Vec4 facadeCol =
                ((b + (side > 0 ? 1 : 0)) % 2 == 0)
                    ? forge::math::Vec4(0.32f, 0.38f, 0.50f, 1.0f)
                    : forge::math::Vec4(0.24f, 0.30f, 0.42f, 1.0f);
            AppendBox(mesh, {bx, bh * 0.5f, bz}, {bw * 0.5f, bh * 0.5f, 4.2f}, facadeCol);
            // Illuminated upper cornice & vertical window strip facing the tracks
            const float innerFaceX = bx - sx * (bw * 0.5f + 0.04f);
            const forge::math::Vec4 winCol =
                (b % 2 == 0) ? forge::math::Vec4(0.95f, 0.84f, 0.40f, 1.0f)
                             : forge::math::Vec4(0.45f, 0.90f, 1.0f, 1.0f);
            AppendBox(mesh, {innerFaceX, bh * 0.72f, bz}, {0.05f, bh * 0.14f, 3.0f}, winCol);
        }
    }

    // 3 pairs of gleaming steel rails + concrete/wood ties
    const int tieCount = std::max(4, static_cast<int>(lengthZ / 1.5f));
    for (int lane = -1; lane <= 1; ++lane) {
        const float lx = static_cast<float>(lane) * kLaneSpacing;
        AppendBox(mesh, {lx - 0.68f, 0.06f, -hz}, {0.07f, 0.06f, hz}, steelRail);
        AppendBox(mesh, {lx + 0.68f, 0.06f, -hz}, {0.07f, 0.06f, hz}, steelRail);
        for (int t = 0; t < tieCount; ++t) {
            const float tz = -(static_cast<float>(t) + 0.5f) * (lengthZ / static_cast<float>(tieCount));
            AppendBox(mesh, {lx, 0.025f, tz}, {1.02f, 0.025f, 0.16f}, woodTie);
        }
    }

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildOverheadGantryMesh() {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 girder{0.18f, 0.21f, 0.25f, 1.0f};
    const forge::math::Vec4 lampGlow{0.25f, 0.85f, 1.0f, 1.0f};

    // Left & right steel truss pillars outside outer lanes
    AppendBox(mesh, {-5.1f, 3.0f, 0.0f}, {0.20f, 3.0f, 0.20f}, girder);
    AppendBox(mesh, {5.1f, 3.0f, 0.0f}, {0.20f, 3.0f, 0.20f}, girder);
    // Overhead crossbar at y = 5.9m
    AppendBox(mesh, {0.0f, 5.9f, 0.0f}, {5.4f, 0.22f, 0.24f}, girder);
    // Overhead signal lamps above each lane
    for (int lane = -1; lane <= 1; ++lane) {
        AppendBox(mesh, {static_cast<float>(lane) * kLaneSpacing, 5.55f, 0.22f},
                  {0.35f, 0.14f, 0.08f}, lampGlow);
    }

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildTrainCarMesh(const forge::math::Vec4& bodyColor,
                                          const forge::math::Vec4& stripeColor) {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 darkChassis{0.05f, 0.055f, 0.065f, 1.0f};
    const forge::math::Vec4 windowGlass{0.03f, 0.07f, 0.12f, 1.0f};
    const forge::math::Vec4 roofSteel{0.42f, 0.45f, 0.49f, 1.0f};
    const forge::math::Vec4 headlight{1.0f, 0.94f, 0.68f, 1.0f};

    // Train spans z in [-5.25, +5.25] (length 10.5m), width 2.24m, roof y = 3.25m
    // Undercarriage & 4 bogie wheel assemblies
    AppendBox(mesh, {0.0f, 0.36f, 0.0f}, {0.98f, 0.22f, 5.10f}, darkChassis);
    for (float bz : {-3.6f, -2.4f, 2.4f, 3.6f}) {
        AppendBox(mesh, {0.0f, 0.28f, bz}, {1.06f, 0.28f, 0.34f}, darkChassis);
    }

    // Main car body shell + roof deck (clear flat top y = 3.25 for rooftop running!)
    AppendBox(mesh, {0.0f, 1.86f, 0.0f}, {1.12f, 1.32f, 5.18f}, bodyColor);
    AppendBox(mesh, {0.0f, 3.21f, 0.0f}, {1.08f, 0.06f, 5.12f}, roofSteel);

    // Racing liveries / side stripes + front windshield + bright headlights
    AppendBox(mesh, {0.0f, 1.25f, 0.0f}, {1.15f, 0.20f, 5.20f}, stripeColor);
    AppendBox(mesh, {0.0f, 2.35f, 5.20f}, {0.82f, 0.42f, 0.06f}, windowGlass);
    AppendBox(mesh, {-0.62f, 1.15f, 5.21f}, {0.16f, 0.14f, 0.05f}, headlight);
    AppendBox(mesh, {0.62f, 1.15f, 5.21f}, {0.16f, 0.14f, 0.05f}, headlight);

    // Side passenger windows along both flanks
    for (float wz : {-3.6f, -1.8f, 0.0f, 1.8f, 3.6f}) {
        AppendBox(mesh, {0.0f, 2.25f, wz}, {1.15f, 0.34f, 0.62f}, windowGlass);
    }

    // Raised AC pods along center roof
    for (float az : {-2.6f, 2.6f}) {
        AppendBox(mesh, {0.0f, 3.30f, az}, {0.55f, 0.06f, 0.90f}, darkChassis);
    }

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildTrainRampMesh() {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 rampYellow{0.92f, 0.66f, 0.08f, 1.0f};
    const forge::math::Vec4 steelFrame{0.16f, 0.18f, 0.22f, 1.0f};

    // Ramp climbs from z = +3.25 (y = 0) up to z = -3.25 (y = 3.25) so player running -Z climbs +Y!
    const float w = 1.08f;
    const forge::math::Vec3 nSlope = glm::normalize(forge::math::Vec3(0.0f, 6.5f, 3.25f));
    AppendQuad(mesh, {-w, 0.02f, 3.25f}, {w, 0.02f, 3.25f}, {w, 3.25f, -3.25f},
               {-w, 3.25f, -3.25f}, nSlope, rampYellow);

    // Solid wedge sidewalls
    AppendBox(mesh, {-w + 0.06f, 0.9f, -1.5f}, {0.06f, 0.9f, 2.2f}, steelFrame);
    AppendBox(mesh, {w - 0.06f, 0.9f, -1.5f}, {0.06f, 0.9f, 2.2f}, steelFrame);
    AppendBox(mesh, {0.0f, 1.6f, -3.15f}, {w, 1.6f, 0.12f}, steelFrame);

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildLowBarrierMesh() {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 red{0.88f, 0.14f, 0.10f, 1.0f};
    const forge::math::Vec4 white{0.92f, 0.92f, 0.94f, 1.0f};
    const forge::math::Vec4 leg{0.18f, 0.20f, 0.24f, 1.0f};

    AppendBox(mesh, {-0.85f, 0.48f, 0.0f}, {0.08f, 0.48f, 0.12f}, leg);
    AppendBox(mesh, {0.85f, 0.48f, 0.0f}, {0.08f, 0.48f, 0.12f}, leg);
    AppendBox(mesh, {0.0f, 0.88f, 0.0f}, {1.05f, 0.18f, 0.12f}, red);
    for (float sx : {-0.62f, 0.0f, 0.62f}) {
        AppendBox(mesh, {sx, 0.88f, 0.0f}, {0.16f, 0.19f, 0.13f}, white);
    }

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildHighBarrierMesh() {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 steel{0.20f, 0.22f, 0.26f, 1.0f};
    const forge::math::Vec4 signAmber{0.95f, 0.56f, 0.08f, 1.0f};
    const forge::math::Vec4 stripeDark{0.08f, 0.09f, 0.11f, 1.0f};

    // High legs with clear roll opening below y = 1.28m
    AppendBox(mesh, {-1.02f, 1.45f, 0.0f}, {0.10f, 1.45f, 0.12f}, steel);
    AppendBox(mesh, {1.02f, 1.45f, 0.0f}, {0.10f, 1.45f, 0.12f}, steel);
    AppendBox(mesh, {0.0f, 2.08f, 0.0f}, {1.12f, 0.72f, 0.16f}, signAmber);
    AppendBox(mesh, {0.0f, 1.42f, 0.0f}, {1.10f, 0.12f, 0.18f}, stripeDark);

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildPowerupMesh(PowerupType type) {
    forge::assets::MeshData mesh;
    if (type == PowerupType::Magnet) {
        const forge::math::Vec4 red{0.92f, 0.14f, 0.12f, 1.0f};
        const forge::math::Vec4 tip{0.82f, 0.86f, 0.92f, 1.0f};
        AppendBox(mesh, {-0.26f, 0.12f, 0.0f}, {0.10f, 0.30f, 0.10f}, red);
        AppendBox(mesh, {0.26f, 0.12f, 0.0f}, {0.10f, 0.30f, 0.10f}, red);
        AppendBox(mesh, {0.0f, -0.18f, 0.0f}, {0.36f, 0.10f, 0.10f}, red);
        AppendBox(mesh, {-0.26f, 0.42f, 0.0f}, {0.11f, 0.10f, 0.11f}, tip);
        AppendBox(mesh, {0.26f, 0.42f, 0.0f}, {0.11f, 0.10f, 0.11f}, tip);
    } else if (type == PowerupType::Jetpack) {
        const forge::math::Vec4 tank{0.95f, 0.48f, 0.08f, 1.0f};
        const forge::math::Vec4 nozzle{0.35f, 0.38f, 0.44f, 1.0f};
        AppendCylinderZ(mesh, {-0.18f, 0.05f, 0.0f}, 0.14f, 0.42f, 12, tank);
        AppendCylinderZ(mesh, {0.18f, 0.05f, 0.0f}, 0.14f, 0.42f, 12, tank);
        AppendBox(mesh, {0.0f, 0.10f, 0.0f}, {0.22f, 0.10f, 0.14f}, nozzle);
        AppendBox(mesh, {-0.18f, -0.32f, 0.0f}, {0.09f, 0.12f, 0.09f}, nozzle);
        AppendBox(mesh, {0.18f, -0.32f, 0.0f}, {0.09f, 0.12f, 0.09f}, nozzle);
    } else if (type == PowerupType::Sneakers) {
        const forge::math::Vec4 upper{0.20f, 0.86f, 0.42f, 1.0f};
        const forge::math::Vec4 sole{0.96f, 0.96f, 0.98f, 1.0f};
        AppendBox(mesh, {0.04f, -0.14f, 0.0f}, {0.36f, 0.10f, 0.18f}, sole);
        AppendBox(mesh, {-0.08f, 0.12f, 0.0f}, {0.20f, 0.22f, 0.16f}, upper);
        AppendBox(mesh, {0.18f, 0.02f, 0.0f}, {0.16f, 0.12f, 0.16f}, upper);
    } else {
        const forge::math::Vec4 star{0.22f, 0.82f, 0.98f, 1.0f};
        AppendBox(mesh, {0.0f, 0.0f, 0.0f}, {0.32f, 0.32f, 0.16f}, star);
        AppendBox(mesh, {0.0f, 0.0f, 0.0f}, {0.26f, 0.26f, 0.24f}, {0.98f, 0.88f, 0.22f, 1.0f},
                  -1, 0.7854f);
    }
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildCoinMesh(float radius) {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 rim{0.96f, 0.76f, 0.10f, 1.0f};
    const forge::math::Vec4 face{1.0f, 0.90f, 0.30f, 1.0f};
    AppendCylinderZ(mesh, {0.0f, 0.0f, 0.0f}, radius, 0.12f, 18, rim);
    AppendCylinderZ(mesh, {0.0f, 0.0f, 0.0f}, radius * 0.66f, 0.15f, 14, face);
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildHoverboardMesh(const forge::math::Vec4& deckColor) {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 trim{0.10f, 0.12f, 0.16f, 1.0f};
    const forge::math::Vec4 glow{0.25f, 0.92f, 1.0f, 1.0f};
    AppendBox(mesh, {0.0f, 0.12f, 0.0f}, {0.32f, 0.045f, 0.78f}, deckColor);
    AppendBox(mesh, {0.0f, 0.07f, 0.0f}, {0.24f, 0.035f, 0.56f}, trim);
    AppendBox(mesh, {0.0f, 0.09f, 0.82f}, {0.22f, 0.04f, 0.08f}, glow);
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildSkinnedRunnerMesh(const CharacterSpec& spec, int baseJoint) {
    forge::assets::MeshData mesh;
    mesh.hasSkin = true;

    const forge::math::Vec4 skin{0.92f, 0.72f, 0.56f, 1.0f};
    const forge::math::Vec4 shoe{0.94f, 0.95f, 0.97f, 1.0f};
    const forge::math::Vec4 pack{0.18f, 0.20f, 0.25f, 1.0f};

    // Joint 0: Pelvis
    AppendBox(mesh, {0.0f, 0.86f, 0.0f}, {0.22f, 0.10f, 0.14f}, spec.pantsColor, baseJoint + 0);

    // Joint 1: Jacket Torso + Zip Stripe + Backpack
    AppendBox(mesh, {0.0f, 1.22f, 0.0f}, {0.24f, 0.27f, 0.16f}, spec.jacketColor, baseJoint + 1);
    AppendBox(mesh, {0.0f, 1.22f, -0.17f}, {0.07f, 0.24f, 0.03f}, spec.trimColor, baseJoint + 1);
    AppendBox(mesh, {0.0f, 1.24f, 0.22f}, {0.18f, 0.22f, 0.10f}, pack, baseJoint + 1);

    // Joint 2: Head + Forward Cap/Visor facing -Z
    AppendBox(mesh, {0.0f, 1.68f, 0.0f}, {0.16f, 0.17f, 0.16f}, skin, baseJoint + 2);
    AppendBox(mesh, {0.0f, 1.80f, 0.01f}, {0.17f, 0.07f, 0.18f}, spec.trimColor, baseJoint + 2);
    AppendBox(mesh, {0.0f, 1.76f, -0.22f}, {0.15f, 0.03f, 0.11f}, spec.trimColor, baseJoint + 2);

    // Joint 3 & 4: Left & Right Arms (shoulder pivot y = 1.42)
    AppendBox(mesh, {-0.32f, 1.18f, 0.0f}, {0.08f, 0.24f, 0.09f}, spec.jacketColor, baseJoint + 3);
    AppendBox(mesh, {-0.32f, 0.92f, 0.0f}, {0.065f, 0.065f, 0.065f}, skin, baseJoint + 3);

    AppendBox(mesh, {0.32f, 1.18f, 0.0f}, {0.08f, 0.24f, 0.09f}, spec.jacketColor, baseJoint + 4);
    AppendBox(mesh, {0.32f, 0.92f, 0.0f}, {0.065f, 0.065f, 0.065f}, skin, baseJoint + 4);

    // Joint 5 & 6: Left & Right Legs + Sneakers (hip pivot y = 0.80)
    AppendBox(mesh, {-0.12f, 0.44f, 0.0f}, {0.095f, 0.34f, 0.10f}, spec.pantsColor, baseJoint + 5);
    AppendBox(mesh, {-0.12f, 0.08f, -0.05f}, {0.10f, 0.08f, 0.16f}, shoe, baseJoint + 5);

    AppendBox(mesh, {0.12f, 0.44f, 0.0f}, {0.095f, 0.34f, 0.10f}, spec.pantsColor, baseJoint + 6);
    AppendBox(mesh, {0.12f, 0.08f, -0.05f}, {0.10f, 0.08f, 0.16f}, shoe, baseJoint + 6);

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::PbrMaterialAsset CreateTrackMaterial() {
    constexpr std::uint32_t kSize = 512;
    forge::assets::PbrMaterialAsset mat;
    mat.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
    mat.metallic = 0.0f;
    mat.roughness = 0.86f;

    forge::assets::TextureData albedo{kSize, kSize, {}};
    forge::assets::TextureData normal{kSize, kSize, {}};
    forge::assets::TextureData mr{kSize, kSize, {}};
    forge::assets::TextureData ao{kSize, kSize, {}};

    const std::size_t count = static_cast<std::size_t>(kSize) * kSize * 4ULL;
    albedo.rgbaPixels.resize(count);
    normal.rgbaPixels.resize(count);
    mr.rgbaPixels.resize(count);
    ao.rgbaPixels.resize(count);

    for (std::uint32_t y = 0; y < kSize; ++y) {
        for (std::uint32_t x = 0; x < kSize; ++x) {
            const std::size_t idx = (static_cast<std::size_t>(y) * kSize + x) * 4ULL;
            const std::uint32_t h1 = Hash2D(static_cast<int>(x), static_cast<int>(y), 711U);
            const std::uint32_t h2 = Hash2D(static_cast<int>(x / 2U), static_cast<int>(y / 2U), 733U);
            const float grit = static_cast<float>(h1 & 255U) / 255.0f;
            const float stone = static_cast<float>(h2 & 255U) / 255.0f;
            const float shade = 0.66f + 0.18f * grit + 0.16f * stone;
            const std::uint8_t c =
                static_cast<std::uint8_t>(std::clamp(shade * 230.0f, 50.0f, 255.0f));
            albedo.rgbaPixels[idx + 0] = c;
            albedo.rgbaPixels[idx + 1] = c;
            albedo.rgbaPixels[idx + 2] = c;
            albedo.rgbaPixels[idx + 3] = 255;

            const forge::math::Vec3 nm = glm::normalize(forge::math::Vec3(
                (grit - 0.5f) * 0.55f, (stone - 0.5f) * 0.55f, 1.0f));
            normal.rgbaPixels[idx + 0] = static_cast<std::uint8_t>((nm.x * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 1] = static_cast<std::uint8_t>((nm.y * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 2] = static_cast<std::uint8_t>((nm.z * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 3] = 255;

            const std::uint8_t roughByte =
                static_cast<std::uint8_t>(std::clamp((0.84f + (grit - 0.5f) * 0.2f) * 255.0f, 40.0f, 255.0f));
            mr.rgbaPixels[idx + 0] = 0;
            mr.rgbaPixels[idx + 1] = roughByte;
            mr.rgbaPixels[idx + 2] = 0;
            mr.rgbaPixels[idx + 3] = 255;

            const std::uint8_t aoByte = static_cast<std::uint8_t>(175 + (h2 & 79U));
            ao.rgbaPixels[idx + 0] = aoByte;
            ao.rgbaPixels[idx + 1] = aoByte;
            ao.rgbaPixels[idx + 2] = aoByte;
            ao.rgbaPixels[idx + 3] = 255;
        }
    }

    mat.albedoTex = std::move(albedo);
    mat.normalTex = std::move(normal);
    mat.metallicRoughnessTex = std::move(mr);
    mat.aoTex = std::move(ao);
    return mat;
}

} // namespace metro_dash
