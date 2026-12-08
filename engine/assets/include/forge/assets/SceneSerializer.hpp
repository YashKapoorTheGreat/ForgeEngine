#pragma once

#include "forge/core/Ecs.hpp"
#include "forge/core/Math.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace forge::assets {

struct TagComponent {
    std::string name{"Entity"};
};

/// @brief Parent-child scene graph hierarchy links.
struct HierarchyComponent {
    forge::ecs::Entity parent{forge::ecs::kNullEntity};
    std::vector<forge::ecs::Entity> children;
};

[[nodiscard]] forge::math::Mat4 ComputeWorldMatrix(const forge::ecs::Registry& registry,
                                                   forge::ecs::Entity entity);
void SetEntityParent(forge::ecs::Registry& registry,
                     forge::ecs::Entity child,
                     forge::ecs::Entity newParent);

struct MeshRendererComponent {
    std::string meshPath{"procedural:cube"};
    std::string materialPreset{"default"}; // "default", "grid", "metal_plate", or texture/gltf path
    std::string albedoPath;
    std::string normalPath;
    std::string metallicRoughnessPath;
    std::string aoPath;
    std::string emissivePath;
    forge::math::Vec4 baseColor{0.85f, 0.85f, 0.85f, 1.0f};
    forge::math::Vec3 emissiveColor{0.0f};
    float metallic{0.1f};
    float roughness{0.45f};
    float aoStrength{1.0f};
    float uvScale{1.0f};
    bool castShadow{true};
    bool visible{true};
};

enum class LightType : std::uint8_t {
    Directional = 0,
    Point,
    Spot
};

struct LightComponent {
    LightType type{LightType::Directional};
    forge::math::Vec3 color{1.0f, 0.98f, 0.95f};
    float intensity{3.0f};
    float range{15.0f};
    float innerConeDeg{20.0f};
    float outerConeDeg{35.0f};
    bool castShadow{true};
};

struct CameraComponent {
    float fovDegrees{70.0f};
    float nearClip{0.08f};
    float farClip{250.0f};
    bool primary{true};
};

/// @brief Versioned JSON scene/prefab serializer supporting hierarchy and full PBR materials.
class SceneSerializer {
public:
    static constexpr std::uint32_t kFormatVersion = 2;

    [[nodiscard]] static std::string SerializeToJson(const forge::ecs::Registry& registry);
    static bool DeserializeFromJson(const std::string& jsonText, forge::ecs::Registry& outRegistry);

    static bool SaveToFile(const std::filesystem::path& path, const forge::ecs::Registry& registry);
    static bool LoadFromFile(const std::filesystem::path& path, forge::ecs::Registry& outRegistry);
};

} // namespace forge::assets
