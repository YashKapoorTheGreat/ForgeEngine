#include "peak_climber/GameData.hpp"

#include "forge/gameplay/SaveSystem.hpp"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace peak_climber {

namespace {

constexpr float kPi = 3.14159265359f;
constexpr float kTwoPi = 6.28318530718f;

void AppendQuad(forge::assets::MeshData& mesh,
                const forge::math::Vec3& p0,
                const forge::math::Vec3& p1,
                const forge::math::Vec3& p2,
                const forge::math::Vec3& p3,
                const forge::math::Vec3& normal,
                const forge::math::Vec4& c0,
                const forge::math::Vec4& c1,
                const forge::math::Vec4& c2,
                const forge::math::Vec4& c3,
                const forge::math::Vec2& uv0,
                const forge::math::Vec2& uv1) {
    const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());
    const forge::math::Vec3 n = glm::normalize(normal);

    forge::assets::Vertex v0, v1, v2, v3;
    v0.position = p0; v0.normal = n; v0.uv = uv0;                 v0.color = c0;
    v1.position = p1; v1.normal = n; v1.uv = {uv1.x, uv0.y};      v1.color = c1;
    v2.position = p2; v2.normal = n; v2.uv = uv1;                 v2.color = c2;
    v3.position = p3; v3.normal = n; v3.uv = {uv0.x, uv1.y};      v3.color = c3;
    mesh.vertices.insert(mesh.vertices.end(), {v0, v1, v2, v3});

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
               float rotZ = 0.0f) {
    const float c = std::cos(rotZ);
    const float s = std::sin(rotZ);
    auto xform = [&](const forge::math::Vec3& v) -> forge::math::Vec3 {
        const float rx = v.x * c - v.y * s;
        const float ry = v.x * s + v.y * c;
        return center + forge::math::Vec3(rx, ry, v.z);
    };
    auto rotDir = [&](const forge::math::Vec3& v) -> forge::math::Vec3 {
        return {v.x * c - v.y * s, v.x * s + v.y * c, v.z};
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
        const auto p0 = xform((n - t - b) * halfExtents);
        const auto p1 = xform((n + t - b) * halfExtents);
        const auto p2 = xform((n + t + b) * halfExtents);
        const auto p3 = xform((n - t + b) * halfExtents);
        AppendQuad(mesh, p0, p1, p2, p3, rotDir(n), color, color, color, color, {0.0f, 0.0f},
                   {1.0f, 1.0f});
    }
}

void AppendCylinderAlongZ(forge::assets::MeshData& mesh,
                          const forge::math::Vec3& center,
                          float radius,
                          float depth,
                          int slices,
                          const forge::math::Vec4& sideColor,
                          const forge::math::Vec4& capColor,
                          const forge::math::Vec4& spokeColor = {0.0f, 0.0f, 0.0f, 0.0f}) {
    const float hz = depth * 0.5f;
    const float zFront = center.z + hz;
    const float zBack = center.z - hz;

    for (int i = 0; i < slices; ++i) {
        const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(slices);
        const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(slices);
        const float x0 = center.x + std::cos(a0) * radius;
        const float y0 = center.y + std::sin(a0) * radius;
        const float x1 = center.x + std::cos(a1) * radius;
        const float y1 = center.y + std::sin(a1) * radius;

        const float am = 0.5f * (a0 + a1);
        const forge::math::Vec3 outN(std::cos(am), std::sin(am), 0.0f);
        const forge::math::Vec4 treadCol =
            (spokeColor.a > 0.0f && (i % 2 == 0)) ? sideColor * 0.78f : sideColor;

        AppendQuad(mesh, {x0, y0, zBack}, {x1, y1, zBack}, {x1, y1, zFront}, {x0, y0, zFront},
                   outN, treadCol, treadCol, treadCol, treadCol, {0.0f, 0.0f}, {1.0f, 1.0f});

        // Front cap (+Z)
        const std::uint32_t cf = static_cast<std::uint32_t>(mesh.vertices.size());
        forge::assets::Vertex cVert;
        cVert.position = {center.x, center.y, zFront};
        cVert.normal = {0.0f, 0.0f, 1.0f};
        cVert.color = capColor;
        cVert.uv = {0.5f, 0.5f};

        forge::assets::Vertex f0 = cVert;
        f0.position = {x0, y0, zFront};
        f0.uv = {0.5f + 0.5f * std::cos(a0), 0.5f + 0.5f * std::sin(a0)};
        forge::assets::Vertex f1 = cVert;
        f1.position = {x1, y1, zFront};
        f1.uv = {0.5f + 0.5f * std::cos(a1), 0.5f + 0.5f * std::sin(a1)};
        mesh.vertices.insert(mesh.vertices.end(), {cVert, f0, f1});
        mesh.indices.insert(mesh.indices.end(), {cf, cf + 1, cf + 2});

        // Back cap (-Z)
        const std::uint32_t cb = static_cast<std::uint32_t>(mesh.vertices.size());
        forge::assets::Vertex bVert = cVert;
        bVert.position = {center.x, center.y, zBack};
        bVert.normal = {0.0f, 0.0f, -1.0f};
        forge::assets::Vertex b0 = f0;
        b0.position.z = zBack;
        b0.normal = {0.0f, 0.0f, -1.0f};
        forge::assets::Vertex b1 = f1;
        b1.position.z = zBack;
        b1.normal = {0.0f, 0.0f, -1.0f};
        mesh.vertices.insert(mesh.vertices.end(), {bVert, b1, b0});
        mesh.indices.insert(mesh.indices.end(), {cb, cb + 1, cb + 2});
    }
}

void AppendSphere(forge::assets::MeshData& mesh,
                  const forge::math::Vec3& center,
                  float radius,
                  int stacks,
                  int slices,
                  const forge::math::Vec4& color) {
    const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (int st = 0; st <= stacks; ++st) {
        const float v = static_cast<float>(st) / static_cast<float>(stacks);
        const float phi = v * kPi;
        for (int sl = 0; sl <= slices; ++sl) {
            const float u = static_cast<float>(sl) / static_cast<float>(slices);
            const float theta = u * kTwoPi;
            const forge::math::Vec3 n(std::sin(phi) * std::cos(theta), std::cos(phi),
                                      std::sin(phi) * std::sin(theta));
            forge::assets::Vertex vert;
            vert.position = center + n * radius;
            vert.normal = n;
            vert.uv = {u, v};
            vert.color = color;
            mesh.vertices.push_back(vert);
        }
    }
    const int ringStride = slices + 1;
    for (int st = 0; st < stacks; ++st) {
        for (int sl = 0; sl < slices; ++sl) {
            const std::uint32_t a = base + static_cast<std::uint32_t>(st * ringStride + sl);
            const std::uint32_t b = a + 1U;
            const std::uint32_t c = a + static_cast<std::uint32_t>(ringStride);
            const std::uint32_t d = c + 1U;
            mesh.indices.insert(mesh.indices.end(), {a, d, b, a, c, d});
        }
    }
}

float SmoothStep01(float t) {
    const float c = std::clamp(t, 0.0f, 1.0f);
    return c * c * (3.0f - 2.0f * c);
}

std::uint32_t Hash2D(int x, int y, std::uint32_t seed) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393U +
                      static_cast<std::uint32_t>(y) * 668265263U + seed * 1442695041U;
    h = (h ^ (h >> 13U)) * 1274126177U;
    return h ^ (h >> 16U);
}

} // namespace

const std::array<StageSpec, kNumStages>& GetStages() {
    static const std::array<StageSpec, kNumStages> kStages = {{
        {
            "emerald_hills",
            "Emerald Hills",
            "Rolling meadows & wooden crests | 9.81 m/s2",
            -9.81f,
            1.02f,
            1.00f,
            1.00f,
            101U,
            0,
            {0.09f, 0.34f, 0.06f, 1.0f},
            {0.15f, 0.08f, 0.04f, 1.0f},
            {0.065f, 0.068f, 0.078f, 1.0f},
            {0.26f, 0.44f, 0.72f, 1.0f},
            0.84f,
            0.0022f,
            3.3f,
        },
        {
            "redrock_canyon",
            "Redrock Canyon",
            "Steep sandstone ridges & canyon drops | 9.81 m/s2",
            -9.81f,
            0.90f,
            1.32f,
            1.15f,
            202U,
            600,
            {0.46f, 0.14f, 0.04f, 1.0f},
            {0.24f, 0.075f, 0.035f, 1.0f},
            {0.11f, 0.045f, 0.035f, 1.0f},
            {0.52f, 0.30f, 0.16f, 1.0f},
            0.88f,
            0.0026f,
            3.5f,
        },
        {
            "frostbite_pass",
            "Frostbite Pass",
            "Slick alpine glaciers & big air | 9.81 m/s2 | Low Grip",
            -9.81f,
            0.60f,
            1.38f,
            1.05f,
            303U,
            1400,
            {0.48f, 0.62f, 0.78f, 1.0f},
            {0.10f, 0.21f, 0.36f, 1.0f},
            {0.055f, 0.088f, 0.145f, 1.0f},
            {0.30f, 0.48f, 0.72f, 1.0f},
            0.30f,
            0.0024f,
            3.1f,
        },
        {
            "crater_zero",
            "Crater Zero (Moon)",
            "Low-gravity craters & mega airtime | 2.60 m/s2",
            -2.60f,
            0.92f,
            1.55f,
            0.92f,
            404U,
            2500,
            {0.20f, 0.22f, 0.26f, 1.0f},
            {0.085f, 0.092f, 0.110f, 1.0f},
            {0.035f, 0.040f, 0.052f, 1.0f},
            {0.03f, 0.05f, 0.11f, 1.0f},
            0.90f,
            0.0018f,
            3.7f,
        },
    }};
    return kStages;
}

const std::array<VehicleSpec, kNumVehicles>& GetVehicles() {
    static const std::array<VehicleSpec, kNumVehicles> kVehicles = {{
        {
            "trail_buggy",
            "Trail Buggy",
            "Balanced RWD off-roader | Agile jumps & flips",
            0,
            1.22f,
            0.34f,
            3.4f,
            1.02f,
            -0.46f,
            0.44f,
            1.35f,
            5.0f,
            0.60f,
            24.0f,
            30.0f,
            26.0f,
            26.0f,
            DriveMode::RWD,
            {0.80f, 0.11f, 0.04f, 1.0f},
            {0.94f, 0.72f, 0.08f, 1.0f},
        },
        {
            "dune_quad",
            "Dune Quad",
            "Lightweight AWD trick machine | Fast rotation",
            750,
            1.08f,
            0.30f,
            2.9f,
            0.90f,
            -0.42f,
            0.42f,
            1.20f,
            5.5f,
            0.52f,
            13.5f,
            33.0f,
            32.0f,
            24.0f,
            DriveMode::AWD,
            {0.06f, 0.44f, 0.74f, 1.0f},
            {0.90f, 0.92f, 0.96f, 1.0f},
        },
        {
            "rally_coupe",
            "Rally Coupe",
            "Wide low-CG AWD racer | High top speed",
            1600,
            1.32f,
            0.32f,
            3.6f,
            1.10f,
            -0.44f,
            0.42f,
            1.40f,
            5.8f,
            0.70f,
            22.0f,
            38.0f,
            24.0f,
            27.0f,
            DriveMode::AWD,
            {0.05f, 0.22f, 0.76f, 1.0f},
            {0.96f, 0.40f, 0.04f, 1.0f},
        },
        {
            "lunar_rover",
            "Lunar Rover",
            "Heavy high-torque 4WD | Oversized tires & tank",
            2800,
            1.36f,
            0.38f,
            4.2f,
            1.15f,
            -0.52f,
            0.54f,
            1.65f,
            4.5f,
            0.68f,
            22.0f,
            28.0f,
            22.0f,
            34.0f,
            DriveMode::AWD,
            {0.62f, 0.66f, 0.72f, 1.0f},
            {0.08f, 0.68f, 0.48f, 1.0f},
        },
    }};
    return kVehicles;
}

GameSaveData::GameSaveData() {
    for (auto& v : upgrades) {
        v.fill(1);
    }
}

int GameSaveData::UpgradeLevel(int vehicleIdx, UpgradeCategory cat) const {
    const std::size_t vi = static_cast<std::size_t>(std::clamp(vehicleIdx, 0, kNumVehicles - 1));
    const std::size_t ci =
        static_cast<std::size_t>(std::clamp(static_cast<int>(cat), 0, kNumUpgradeCategories - 1));
    return std::clamp(upgrades[vi][ci], 1, kMaxUpgradeLevel);
}

int GameSaveData::NextUpgradeCost(int vehicleIdx, UpgradeCategory cat) const {
    const int lv = UpgradeLevel(vehicleIdx, cat);
    if (lv >= kMaxUpgradeLevel) {
        return 0;
    }
    return 150 * lv * lv;
}

bool GameSaveData::TryUpgrade(int vehicleIdx, UpgradeCategory cat) {
    const std::size_t vi = static_cast<std::size_t>(std::clamp(vehicleIdx, 0, kNumVehicles - 1));
    const std::size_t ci =
        static_cast<std::size_t>(std::clamp(static_cast<int>(cat), 0, kNumUpgradeCategories - 1));
    const int cost = NextUpgradeCost(static_cast<int>(vi), cat);
    if (cost <= 0 || coins < cost) {
        return false;
    }
    coins -= cost;
    upgrades[vi][ci] += 1;
    return true;
}

bool GameSaveData::TryUnlockVehicle(int vehicleIdx) {
    if (vehicleIdx < 0 || vehicleIdx >= kNumVehicles) {
        return false;
    }
    const auto ui = static_cast<std::size_t>(vehicleIdx);
    if (unlockedVehicles[ui]) {
        selectedVehicle = vehicleIdx;
        return true;
    }
    const int cost = GetVehicles()[ui].unlockCost;
    if (coins < cost) {
        return false;
    }
    coins -= cost;
    unlockedVehicles[ui] = true;
    selectedVehicle = vehicleIdx;
    return true;
}

bool GameSaveData::TryUnlockStage(int stageIdx) {
    if (stageIdx < 0 || stageIdx >= kNumStages) {
        return false;
    }
    const auto ui = static_cast<std::size_t>(stageIdx);
    if (unlockedStages[ui]) {
        selectedStage = stageIdx;
        return true;
    }
    const int cost = GetStages()[ui].unlockCost;
    if (coins < cost) {
        return false;
    }
    coins -= cost;
    unlockedStages[ui] = true;
    selectedStage = stageIdx;
    return true;
}

bool GameSaveData::SaveToDir(const std::filesystem::path& saveDir) const {
    forge::gameplay::SaveSystem saver(saveDir);
    nlohmann::json root;
    root["coins"] = coins;
    root["selectedVehicle"] = selectedVehicle;
    root["selectedStage"] = selectedStage;
    root["unlockedVehicles"] = unlockedVehicles;
    root["unlockedStages"] = unlockedStages;
    root["upgrades"] = upgrades;
    root["bestDistances"] = bestDistances;
    root["settings"] = {
        {"masterVolume", settings.masterVolume},
        {"musicVolume", settings.musicVolume},
        {"sfxVolume", settings.sfxVolume},
        {"lowPowerMode", settings.lowPowerMode},
    };
    return saver.SaveSlot("peak_climber", root);
}

GameSaveData GameSaveData::LoadFromDir(const std::filesystem::path& saveDir) {
    GameSaveData out;
    forge::gameplay::SaveSystem saver(saveDir);
    auto loaded = saver.LoadSlot("peak_climber");
    if (!loaded.has_value()) {
        return out;
    }
    const auto& r = *loaded;
    out.coins = r.value("coins", out.coins);
    out.selectedVehicle = std::clamp(r.value("selectedVehicle", 0), 0, kNumVehicles - 1);
    out.selectedStage = std::clamp(r.value("selectedStage", 0), 0, kNumStages - 1);
    if (r.contains("unlockedVehicles") && r["unlockedVehicles"].is_array()) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(kNumVehicles) && i < r["unlockedVehicles"].size(); ++i) {
            out.unlockedVehicles[i] = r["unlockedVehicles"][i].get<bool>();
        }
    }
    out.unlockedVehicles[0] = true;
    if (r.contains("unlockedStages") && r["unlockedStages"].is_array()) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(kNumStages) && i < r["unlockedStages"].size(); ++i) {
            out.unlockedStages[i] = r["unlockedStages"][i].get<bool>();
        }
    }
    out.unlockedStages[0] = true;
    if (r.contains("upgrades") && r["upgrades"].is_array()) {
        for (std::size_t v = 0; v < static_cast<std::size_t>(kNumVehicles) && v < r["upgrades"].size(); ++v) {
            for (std::size_t c = 0; c < static_cast<std::size_t>(kNumUpgradeCategories) && c < r["upgrades"][v].size(); ++c) {
                out.upgrades[v][c] = std::clamp(r["upgrades"][v][c].get<int>(), 1, kMaxUpgradeLevel);
            }
        }
    }
    if (r.contains("bestDistances") && r["bestDistances"].is_array()) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(kNumStages) && i < r["bestDistances"].size(); ++i) {
            out.bestDistances[i] = std::max(0.0f, r["bestDistances"][i].get<float>());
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

float EvaluateStageHeight(int stageIdx, float x) {
    const auto& stage = GetStages()[static_cast<std::size_t>(std::clamp(stageIdx, 0, kNumStages - 1))];
    if (x < -12.0f) {
        return 0.0f;
    }

    // Flat starting launch pad around x = [0, 12], then gradually increasing hills.
    const float blend = SmoothStep01((x - 10.0f) / 22.0f);
    const float f = stage.hillFrequency;
    const float phase = static_cast<float>(stage.seed) * 0.137f;

    // Gradual macro difficulty curve as distance increases past 100m, 300m, etc.
    const float dist = std::max(0.0f, x - 10.0f);
    const float diffScale = std::clamp(0.75f + dist / 380.0f, 0.75f, 2.35f);

    float h = 0.0f;
    h += 2.3f * std::sin(x * 0.085f * f + phase);
    h += 1.35f * std::sin(x * 0.19f * f + phase * 1.7f);
    h += 0.65f * std::cos(x * 0.37f * f + phase * 0.5f);

    if (stageIdx == 1) {
        // Canyon mesas & sharp crests
        h += 0.90f * std::sin(x * 0.042f + 0.8f) + 0.55f * std::cos(x * 0.28f);
    } else if (stageIdx == 2) {
        // Smooth rolling alpine ski jumps
        h += 1.25f * std::sin(x * 0.055f + 1.2f);
    } else if (stageIdx == 3) {
        // Crater dips and launch lips
        h += 1.50f * std::sin(x * 0.068f) + 0.75f * std::cos(x * 0.24f);
    }

    // Gentle upward climb tendency over long distances
    const float trend = 0.015f * dist * stage.hillAmplitude;
    return (h * stage.hillAmplitude * diffScale + trend) * blend;
}

forge::assets::MeshData BuildTerrainChunkMesh(int stageIdx, float xStart, float xEnd, float step) {
    const auto& stage = GetStages()[static_cast<std::size_t>(std::clamp(stageIdx, 0, kNumStages - 1))];
    forge::assets::MeshData mesh;
    const int segs = std::max(4, static_cast<int>(std::ceil((xEnd - xStart) / step)));
    const float dx = (xEnd - xStart) / static_cast<float>(segs);

    constexpr float kZFront = 1.65f;
    constexpr float kZBack = -1.65f;
    constexpr float kRimDrop = 0.42f;
    constexpr float kCliffDepth = 26.0f;

    for (int i = 0; i < segs; ++i) {
        const float x0 = xStart + static_cast<float>(i) * dx;
        const float x1 = x0 + dx;
        const float y0 = EvaluateStageHeight(stageIdx, x0);
        const float y1 = EvaluateStageHeight(stageIdx, x1);

        const forge::math::Vec3 slopeVec = glm::normalize(forge::math::Vec3(dx, y1 - y0, 0.0f));
        const forge::math::Vec3 topN(-slopeVec.y, slopeVec.x, 0.0f);

        const float u0 = x0 * 0.22f;
        const float u1 = x1 * 0.22f;

        // Top driving surface (road + grass/sand/snow/regolith crust)
        AppendQuad(mesh, {x0, y0, kZBack}, {x1, y1, kZBack}, {x1, y1, kZFront}, {x0, y0, kZFront},
                   topN, stage.surfaceColor, stage.surfaceColor, stage.surfaceColor,
                   stage.surfaceColor, {u0, 0.0f}, {u1, 1.0f});

        // Upper bevel lip (deep shadowed overhang rim facing viewer +Z for crisp separation)
        AppendQuad(mesh, {x0, y0 - kRimDrop, kZFront + 0.08f},
                   {x1, y1 - kRimDrop, kZFront + 0.08f}, {x1, y1, kZFront}, {x0, y0, kZFront},
                   {0.0f, 0.20f, 0.98f}, stage.surfaceColor * 0.56f, stage.surfaceColor * 0.56f,
                   stage.surfaceColor * 0.90f, stage.surfaceColor * 0.90f, {u0, 0.0f},
                   {u1, 0.30f});

        // Sub-surface soil band
        const float yMid0 = y0 - 3.8f;
        const float yMid1 = y1 - 3.8f;
        AppendQuad(mesh, {x0, yMid0, kZFront + 0.02f}, {x1, yMid1, kZFront + 0.02f},
                   {x1, y1 - kRimDrop, kZFront + 0.08f}, {x0, y0 - kRimDrop, kZFront + 0.08f},
                   {0.0f, 0.05f, 1.0f}, stage.soilColor * 0.72f, stage.soilColor * 0.72f,
                   stage.soilColor, stage.soilColor, {u0, 0.30f}, {u1, 1.80f});

        // Deep cliff strata band (crisp rock grain tiling)
        const float yBot0 = y0 - kCliffDepth;
        const float yBot1 = y1 - kCliffDepth;
        AppendQuad(mesh, {x0, yBot0, kZFront}, {x1, yBot1, kZFront},
                   {x1, yMid1, kZFront + 0.02f}, {x0, yMid0, kZFront + 0.02f}, {0.0f, 0.0f, 1.0f},
                   stage.rockColor * 0.55f, stage.rockColor * 0.55f, stage.rockColor,
                   stage.rockColor, {u0, 0.0f}, {u1, 9.5f});
    }

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildBackdropRidgeMesh(int stageIdx,
                                             float xStart,
                                             float xEnd,
                                             float zDepth,
                                             float heightScale,
                                             const forge::math::Vec4& tint) {
    forge::assets::MeshData mesh;
    const int segs = 20;
    const float dx = (xEnd - xStart) / static_cast<float>(segs);
    const float phase = static_cast<float>(stageIdx) * 1.37f + std::abs(zDepth) * 0.19f;

    auto evalRidge = [&](float x) -> float {
        const float base = EvaluateStageHeight(stageIdx, x * 0.55f);
        const float peak =
            heightScale * (4.5f + 3.8f * std::sin(x * 0.045f + phase) +
                           2.1f * std::cos(x * 0.11f + phase * 1.4f) +
                           0.9f * std::sin(x * 0.23f - phase));
        return base + peak;
    };

    for (int i = 0; i < segs; ++i) {
        const float x0 = xStart + static_cast<float>(i) * dx;
        const float x1 = x0 + dx;
        const float yTop0 = evalRidge(x0);
        const float yTop1 = evalRidge(x1);
        const float yBot0 = yTop0 - 38.0f;
        const float yBot1 = yTop1 - 38.0f;
        const forge::math::Vec4 botCol = tint * 0.72f;
        AppendQuad(mesh, {x0, yBot0, zDepth}, {x1, yBot1, zDepth}, {x1, yTop1, zDepth},
                   {x0, yTop0, zDepth}, {0.0f, 0.0f, 1.0f}, botCol, botCol, tint, tint,
                   {0.0f, 0.0f}, {1.0f, 1.0f});
    }

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildStageDecorMesh(int stageIdx) {
    forge::assets::MeshData mesh;
    if (stageIdx == 0) {
        // Pine tree: brown trunk + 3 layered conifer tiers
        AppendBox(mesh, {0.0f, 0.7f, 0.0f}, {0.16f, 0.7f, 0.16f}, {0.38f, 0.24f, 0.12f, 1.0f});
        AppendBox(mesh, {0.0f, 1.6f, 0.0f}, {0.95f, 0.55f, 0.55f}, {0.14f, 0.44f, 0.18f, 1.0f});
        AppendBox(mesh, {0.0f, 2.3f, 0.0f}, {0.72f, 0.50f, 0.44f}, {0.18f, 0.52f, 0.22f, 1.0f});
        AppendBox(mesh, {0.0f, 2.95f, 0.0f}, {0.42f, 0.42f, 0.30f}, {0.22f, 0.60f, 0.26f, 1.0f});
    } else if (stageIdx == 1) {
        // Saguaro cactus
        const forge::math::Vec4 cac{0.20f, 0.56f, 0.24f, 1.0f};
        AppendBox(mesh, {0.0f, 1.1f, 0.0f}, {0.18f, 1.1f, 0.18f}, cac);
        AppendBox(mesh, {-0.34f, 1.15f, 0.0f}, {0.22f, 0.12f, 0.12f}, cac);
        AppendBox(mesh, {-0.48f, 1.50f, 0.0f}, {0.12f, 0.42f, 0.12f}, cac);
        AppendBox(mesh, {0.34f, 1.35f, 0.0f}, {0.22f, 0.12f, 0.12f}, cac);
        AppendBox(mesh, {0.48f, 1.68f, 0.0f}, {0.12f, 0.40f, 0.12f}, cac);
    } else if (stageIdx == 2) {
        // Frost alpine crystal spire + snow-capped boulder
        AppendBox(mesh, {0.0f, 0.9f, 0.0f}, {0.34f, 0.95f, 0.34f}, {0.60f, 0.85f, 0.98f, 1.0f},
                  0.12f);
        AppendBox(mesh, {0.42f, 0.55f, 0.0f}, {0.26f, 0.60f, 0.26f}, {0.76f, 0.92f, 1.0f, 1.0f},
                  -0.18f);
    } else {
        // Moon crater comm beacon + solar array
        AppendBox(mesh, {0.0f, 0.95f, 0.0f}, {0.10f, 0.95f, 0.10f}, {0.78f, 0.80f, 0.84f, 1.0f});
        AppendBox(mesh, {0.0f, 1.70f, 0.0f}, {0.65f, 0.22f, 0.12f}, {0.16f, 0.36f, 0.72f, 1.0f},
                  -0.25f);
        AppendSphere(mesh, {0.0f, 2.05f, 0.0f}, 0.16f, 8, 12, {0.98f, 0.78f, 0.22f, 1.0f});
    }
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildVehicleChassisMesh(const VehicleSpec& spec) {
    forge::assets::MeshData mesh;
    const float w = spec.chassisHalfW;
    const float h = spec.chassisHalfH;
    const forge::math::Vec4 carbon{0.045f, 0.050f, 0.060f, 1.0f};
    const forge::math::Vec4 chrome{0.58f, 0.62f, 0.68f, 1.0f};
    const forge::math::Vec4 glass{0.025f, 0.060f, 0.110f, 1.0f};
    const forge::math::Vec4 headlight{1.0f, 0.94f, 0.70f, 1.0f};
    const forge::math::Vec4 taillight{0.92f, 0.08f, 0.06f, 1.0f};

    // Dark heavy skid pan & flared wheel well mudguards for strong dark silhouette framing
    AppendBox(mesh, {0.0f, -h * 0.62f, 0.0f}, {w * 0.90f, h * 0.26f, 0.46f}, carbon);
    AppendBox(mesh, {-spec.wheelbaseHalf, h * 0.18f, 0.0f}, {0.36f, 0.09f, 0.56f}, carbon, 0.06f);
    AppendBox(mesh, {spec.wheelbaseHalf, h * 0.22f, 0.0f}, {0.34f, 0.09f, 0.56f}, carbon, -0.08f);

    // Sculpted lower body tub + recessed dark rocker sill
    AppendBox(mesh, {0.0f, -h * 0.16f, 0.0f}, {w * 0.94f, h * 0.54f, 0.50f}, spec.paintColor);
    AppendBox(mesh, {0.0f, -h * 0.44f, 0.0f}, {w * 0.64f, h * 0.16f, 0.53f}, carbon);

    // Nose hood + grille intake
    AppendBox(mesh, {w * 0.56f, h * 0.28f, 0.0f}, {w * 0.36f, h * 0.36f, 0.45f}, spec.paintColor,
              -0.18f);
    AppendBox(mesh, {w * 0.88f, h * 0.14f, 0.0f}, {0.06f, h * 0.26f, 0.36f}, carbon);

    // Contrasting racing stripe + door number badge
    AppendBox(mesh, {w * 0.12f, h * 0.34f, 0.0f}, {w * 0.74f, h * 0.11f, 0.525f}, spec.accentColor);
    AppendBox(mesh, {-w * 0.08f, -h * 0.04f, 0.0f}, {0.26f, 0.20f, 0.52f}, {0.92f, 0.93f, 0.95f, 1.0f});

    // Dark tinted cockpit windshield + steel rollcage + roof rack/spoiler
    AppendBox(mesh, {w * 0.24f, h * 1.02f, 0.0f}, {0.04f, h * 0.68f, 0.36f}, glass, 0.42f);
    AppendBox(mesh, {-w * 0.46f, h * 1.15f, 0.36f}, {0.065f, h * 0.88f, 0.055f}, carbon, -0.22f);
    AppendBox(mesh, {-w * 0.46f, h * 1.15f, -0.36f}, {0.065f, h * 0.88f, 0.055f}, carbon, -0.22f);
    AppendBox(mesh, {w * 0.26f, h * 1.12f, 0.36f}, {0.055f, h * 0.82f, 0.055f}, carbon, 0.38f);
    AppendBox(mesh, {w * 0.26f, h * 1.12f, -0.36f}, {0.055f, h * 0.82f, 0.055f}, carbon, 0.38f);
    AppendBox(mesh, {-w * 0.12f, h * 1.84f, 0.0f}, {w * 0.38f, 0.065f, 0.42f}, spec.accentColor);

    // Exposed chrome engine header + twin angled exhaust stacks + sporty wing
    AppendBox(mesh, {-w * 0.72f, h * 0.46f, 0.0f}, {w * 0.24f, h * 0.34f, 0.40f}, chrome);
    AppendBox(mesh, {-w * 1.02f, h * 0.24f, 0.22f}, {0.18f, 0.065f, 0.065f}, carbon, 0.28f);
    AppendBox(mesh, {-w * 1.02f, h * 0.24f, -0.22f}, {0.18f, 0.065f, 0.065f}, carbon, 0.28f);
    AppendBox(mesh, {-w * 0.90f, h * 0.98f, 0.0f}, {0.22f, 0.055f, 0.52f}, spec.paintColor, 0.22f);

    // Chrome bull-bar bumper + sharp head/taillight lenses
    AppendBox(mesh, {w * 0.98f, -h * 0.02f, 0.0f}, {0.08f, h * 0.28f, 0.54f}, chrome);
    AppendBox(mesh, {w * 0.96f, h * 0.22f, 0.28f}, {0.05f, 0.09f, 0.11f}, headlight);
    AppendBox(mesh, {w * 0.96f, h * 0.22f, -0.28f}, {0.05f, 0.09f, 0.11f}, headlight);
    AppendBox(mesh, {-w * 0.96f, h * 0.14f, 0.30f}, {0.045f, 0.08f, 0.12f}, taillight);
    AppendBox(mesh, {-w * 0.96f, h * 0.14f, -0.30f}, {0.045f, 0.08f, 0.12f}, taillight);

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildWheelMesh(float radius,
                                       float width,
                                       const forge::math::Vec4& rimColor) {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 rubber{0.035f, 0.038f, 0.042f, 1.0f};
    const forge::math::Vec4 darkHub{0.10f, 0.11f, 0.13f, 1.0f};
    const forge::math::Vec4 chromeLug{0.84f, 0.86f, 0.90f, 1.0f};

    // Deep black outer tire + crisp knobby cleats around perimeter so spin is super crisp
    AppendCylinderAlongZ(mesh, {0.0f, 0.0f, 0.0f}, radius * 0.96f, width, 24, rubber, rubber);
    for (int i = 0; i < 12; ++i) {
        const float ang = kTwoPi * static_cast<float>(i) / 12.0f;
        const forge::math::Vec3 cleatPos(std::cos(ang) * radius * 0.96f,
                                         std::sin(ang) * radius * 0.96f, 0.0f);
        AppendBox(mesh, cleatPos, {0.032f, 0.055f, width * 0.46f}, rubber * 1.25f, ang);
    }

    // Recessed brake drum + metallic outer rim lip + 6-spoke wheel
    AppendCylinderAlongZ(mesh, {0.0f, 0.0f, 0.0f}, radius * 0.58f, width + 0.03f, 18, darkHub,
                         darkHub);
    AppendCylinderAlongZ(mesh, {0.0f, 0.0f, 0.0f}, radius * 0.44f, width + 0.05f, 16, rimColor,
                         rimColor);
    for (int s = 0; s < 3; ++s) {
        const float sa = kPi * static_cast<float>(s) / 3.0f;
        AppendBox(mesh, {0.0f, 0.0f, 0.0f}, {radius * 0.56f, radius * 0.085f, width * 0.58f},
                  rimColor, sa);
    }
    AppendCylinderAlongZ(mesh, {0.0f, 0.0f, 0.0f}, radius * 0.15f, width + 0.08f, 12, chromeLug,
                         chromeLug);

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildDriverMesh(const forge::math::Vec4& suitColor) {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 helmet{0.92f, 0.94f, 0.97f, 1.0f};
    const forge::math::Vec4 visor{0.02f, 0.08f, 0.16f, 1.0f};
    const forge::math::Vec4 gloves{0.08f, 0.09f, 0.10f, 1.0f};
    const forge::math::Vec4 scarf{0.85f, 0.18f, 0.12f, 1.0f};

    // Helmet + stripe + crisp glossy visor
    AppendSphere(mesh, {0.0f, 0.0f, 0.0f}, 0.24f, 12, 16, helmet);
    AppendBox(mesh, {0.0f, 0.21f, 0.0f}, {0.16f, 0.045f, 0.055f}, suitColor, 0.1f);
    AppendBox(mesh, {0.17f, 0.02f, 0.0f}, {0.095f, 0.085f, 0.185f}, visor);
    // Torso & trailing scarf
    AppendBox(mesh, {-0.03f, -0.34f, 0.0f}, {0.16f, 0.20f, 0.20f}, suitColor, 0.12f);
    AppendBox(mesh, {-0.26f, -0.18f, 0.08f}, {0.18f, 0.05f, 0.07f}, scarf, -0.18f);
    // Arms gripping steering wheel
    AppendBox(mesh, {0.20f, -0.26f, 0.18f}, {0.18f, 0.06f, 0.06f}, gloves, -0.25f);
    AppendBox(mesh, {0.20f, -0.26f, -0.18f}, {0.18f, 0.06f, 0.06f}, gloves, -0.25f);

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildCoinMesh(float radius) {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 goldOuter{0.98f, 0.78f, 0.14f, 1.0f};
    const forge::math::Vec4 goldInner{1.00f, 0.90f, 0.35f, 1.0f};
    AppendCylinderAlongZ(mesh, {0.0f, 0.0f, 0.0f}, radius, 0.14f, 20, goldOuter, goldOuter);
    AppendCylinderAlongZ(mesh, {0.0f, 0.0f, 0.0f}, radius * 0.66f, 0.17f, 16, goldInner, goldInner);
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildFuelCanMesh() {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 redCan{0.92f, 0.14f, 0.12f, 1.0f};
    const forge::math::Vec4 yellowBand{0.98f, 0.84f, 0.18f, 1.0f};
    const forge::math::Vec4 capCol{0.82f, 0.84f, 0.88f, 1.0f};

    // Main jerrycan body
    AppendBox(mesh, {0.0f, 0.0f, 0.0f}, {0.34f, 0.42f, 0.22f}, redCan);
    // Hazard/fuel band
    AppendBox(mesh, {0.0f, -0.04f, 0.0f}, {0.35f, 0.09f, 0.23f}, yellowBand);
    // Handle & pouring spout
    AppendBox(mesh, {-0.14f, 0.46f, 0.0f}, {0.14f, 0.06f, 0.12f}, redCan);
    AppendBox(mesh, {0.20f, 0.48f, 0.0f}, {0.07f, 0.11f, 0.07f}, capCol, -0.35f);

    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::PbrMaterialAsset CreateStageTerrainMaterial(const StageSpec& stage) {
    constexpr std::uint32_t kSize = 512;
    forge::assets::PbrMaterialAsset mat;
    mat.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
    mat.metallic = 0.0f;
    mat.roughness = stage.surfaceRoughness;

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
            const std::uint32_t h1 = Hash2D(static_cast<int>(x), static_cast<int>(y), stage.seed);
            const std::uint32_t h2 =
                Hash2D(static_cast<int>(x / 3U), static_cast<int>(y / 3U), stage.seed + 17U);
            const float fine = static_cast<float>(h1 & 255U) / 255.0f;
            const float pebble = static_cast<float>(h2 & 255U) / 255.0f;
            const float strata =
                0.5f + 0.5f * std::sin(static_cast<float>(y) * 0.16f + pebble * 2.1f);
            const float shade = 0.68f + 0.12f * fine + 0.14f * pebble + 0.18f * strata;
            const std::uint8_t c =
                static_cast<std::uint8_t>(std::clamp(shade * 235.0f, 55.0f, 255.0f));
            albedo.rgbaPixels[idx + 0] = c;
            albedo.rgbaPixels[idx + 1] = c;
            albedo.rgbaPixels[idx + 2] = c;
            albedo.rgbaPixels[idx + 3] = 255;

            const float gx = (fine - 0.5f) * 0.45f + (pebble - 0.5f) * 0.35f;
            const float gy =
                std::cos(static_cast<float>(y) * 0.16f + pebble * 2.1f) * 0.36f +
                (fine - 0.5f) * 0.25f;
            const forge::math::Vec3 nm = glm::normalize(forge::math::Vec3(gx, gy, 1.0f));
            normal.rgbaPixels[idx + 0] = static_cast<std::uint8_t>((nm.x * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 1] = static_cast<std::uint8_t>((nm.y * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 2] = static_cast<std::uint8_t>((nm.z * 0.5f + 0.5f) * 255.0f);
            normal.rgbaPixels[idx + 3] = 255;

            const std::uint8_t roughByte = static_cast<std::uint8_t>(
                std::clamp((0.86f + (fine - 0.5f) * 0.18f) * 255.0f, 40.0f, 255.0f));
            mr.rgbaPixels[idx + 0] = 0;
            mr.rgbaPixels[idx + 1] = roughByte;
            mr.rgbaPixels[idx + 2] = 0;
            mr.rgbaPixels[idx + 3] = 255;

            const std::uint8_t aoByte = static_cast<std::uint8_t>(
                std::clamp((0.68f + 0.32f * strata) * 255.0f, 130.0f, 255.0f));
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

} // namespace peak_climber
