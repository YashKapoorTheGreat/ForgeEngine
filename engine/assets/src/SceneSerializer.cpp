#include "forge/assets/SceneSerializer.hpp"

#include "forge/platform/FileSystem.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <unordered_map>

namespace forge::assets {

namespace {

nlohmann::json Vec3ToJson(const forge::math::Vec3& v) {
    return nlohmann::json::array({v.x, v.y, v.z});
}

nlohmann::json Vec4ToJson(const forge::math::Vec4& v) {
    return nlohmann::json::array({v.x, v.y, v.z, v.w});
}

nlohmann::json QuatToJson(const forge::math::Quat& q) {
    return nlohmann::json::array({q.w, q.x, q.y, q.z});
}

forge::math::Vec3 JsonToVec3(const nlohmann::json& j) {
    return {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()};
}

forge::math::Vec4 JsonToVec4(const nlohmann::json& j) {
    return {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>(), j.at(3).get<float>()};
}

forge::math::Quat JsonToQuat(const nlohmann::json& j) {
    return {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>(), j.at(3).get<float>()};
}

bool IsDescendant(const forge::ecs::Registry& registry,
                  forge::ecs::Entity candidateParent,
                  forge::ecs::Entity child) {
    forge::ecs::Entity cur = candidateParent;
    int guard = 0;
    while (cur != forge::ecs::kNullEntity && registry.Valid(cur) && guard++ < 64) {
        if (cur == child) {
            return true;
        }
        if (!registry.Has<HierarchyComponent>(cur)) {
            break;
        }
        cur = registry.Get<HierarchyComponent>(cur).parent;
    }
    return false;
}

} // namespace

forge::math::Mat4 ComputeWorldMatrix(const forge::ecs::Registry& registry,
                                     forge::ecs::Entity entity) {
    forge::math::Mat4 mat(1.0f);
    if (!registry.Valid(entity)) {
        return mat;
    }
    if (registry.Has<forge::math::Transform>(entity)) {
        mat = registry.Get<forge::math::Transform>(entity).ToMatrix();
    }
    if (registry.Has<HierarchyComponent>(entity)) {
        const auto parent = registry.Get<HierarchyComponent>(entity).parent;
        if (parent != forge::ecs::kNullEntity && registry.Valid(parent)) {
            return ComputeWorldMatrix(registry, parent) * mat;
        }
    }
    return mat;
}

void SetEntityParent(forge::ecs::Registry& registry,
                     forge::ecs::Entity child,
                     forge::ecs::Entity newParent) {
    if (!registry.Valid(child) || child == newParent || IsDescendant(registry, newParent, child)) {
        return;
    }
    if (!registry.Has<HierarchyComponent>(child)) {
        registry.Emplace<HierarchyComponent>(child);
    }
    auto& childHier = registry.Get<HierarchyComponent>(child);
    if (childHier.parent != forge::ecs::kNullEntity && registry.Valid(childHier.parent) &&
        registry.Has<HierarchyComponent>(childHier.parent)) {
        auto& oldChildren = registry.Get<HierarchyComponent>(childHier.parent).children;
        std::erase(oldChildren, child);
    }
    childHier.parent = newParent;
    if (newParent != forge::ecs::kNullEntity && registry.Valid(newParent)) {
        if (!registry.Has<HierarchyComponent>(newParent)) {
            registry.Emplace<HierarchyComponent>(newParent);
        }
        auto& newChildren = registry.Get<HierarchyComponent>(newParent).children;
        if (std::find(newChildren.begin(), newChildren.end(), child) == newChildren.end()) {
            newChildren.push_back(child);
        }
    }
}

std::string SceneSerializer::SerializeToJson(const forge::ecs::Registry& registry) {
    nlohmann::json root;
    root["version"] = kFormatVersion;
    root["entities"] = nlohmann::json::array();

    const auto& raw = registry.Raw();
    for (auto entity : raw.view<entt::entity>()) {
        nlohmann::json entJson;
        entJson["id"] = static_cast<std::uint32_t>(entt::to_integral(entity));
        if (registry.Has<HierarchyComponent>(entity)) {
            const auto& h = registry.Get<HierarchyComponent>(entity);
            if (h.parent != forge::ecs::kNullEntity) {
                entJson["parent"] = static_cast<std::uint32_t>(entt::to_integral(h.parent));
            }
        }
        if (registry.Has<TagComponent>(entity)) {
            entJson["tag"] = registry.Get<TagComponent>(entity).name;
        }
        if (registry.Has<forge::math::Transform>(entity)) {
            const auto& t = registry.Get<forge::math::Transform>(entity);
            entJson["transform"] = {{"position", Vec3ToJson(t.position)},
                                    {"rotation", QuatToJson(t.rotation)},
                                    {"scale", Vec3ToJson(t.scale)}};
        }
        if (registry.Has<MeshRendererComponent>(entity)) {
            const auto& mr = registry.Get<MeshRendererComponent>(entity);
            entJson["meshRenderer"] = {{"meshPath", mr.meshPath},
                                       {"materialPreset", mr.materialPreset},
                                       {"albedoPath", mr.albedoPath},
                                       {"normalPath", mr.normalPath},
                                       {"metallicRoughnessPath", mr.metallicRoughnessPath},
                                       {"aoPath", mr.aoPath},
                                       {"emissivePath", mr.emissivePath},
                                       {"baseColor", Vec4ToJson(mr.baseColor)},
                                       {"emissiveColor", Vec3ToJson(mr.emissiveColor)},
                                       {"metallic", mr.metallic},
                                       {"roughness", mr.roughness},
                                       {"aoStrength", mr.aoStrength},
                                       {"uvScale", mr.uvScale},
                                       {"castShadow", mr.castShadow}};
        }
        if (registry.Has<LightComponent>(entity)) {
            const auto& l = registry.Get<LightComponent>(entity);
            entJson["light"] = {{"type", static_cast<int>(l.type)},
                                {"color", Vec3ToJson(l.color)},
                                {"intensity", l.intensity},
                                {"range", l.range},
                                {"innerConeDeg", l.innerConeDeg},
                                {"outerConeDeg", l.outerConeDeg},
                                {"castShadow", l.castShadow}};
        }
        if (registry.Has<CameraComponent>(entity)) {
            const auto& c = registry.Get<CameraComponent>(entity);
            entJson["camera"] = {{"fovDegrees", c.fovDegrees},
                                 {"nearClip", c.nearClip},
                                 {"farClip", c.farClip},
                                 {"primary", c.primary}};
        }
        root["entities"].push_back(std::move(entJson));
    }

    return root.dump(2);
}

bool SceneSerializer::DeserializeFromJson(const std::string& jsonText,
                                          forge::ecs::Registry& outRegistry) {
    nlohmann::json root = nlohmann::json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.contains("version") || !root.contains("entities")) {
        return false;
    }
    const auto ver = root["version"].get<std::uint32_t>();
    if (ver != 1 && ver != kFormatVersion) {
        return false;
    }

    outRegistry.Clear();
    std::unordered_map<std::uint32_t, forge::ecs::Entity> idMap;
    std::vector<std::pair<forge::ecs::Entity, std::uint32_t>> pendingParents;

    for (const auto& entJson : root["entities"]) {
        const auto e = outRegistry.Create();
        if (entJson.contains("id")) {
            idMap[entJson["id"].get<std::uint32_t>()] = e;
        }
        if (entJson.contains("parent")) {
            pendingParents.emplace_back(e, entJson["parent"].get<std::uint32_t>());
        }
        if (entJson.contains("tag")) {
            outRegistry.Emplace<TagComponent>(e, TagComponent{entJson["tag"].get<std::string>()});
        }
        if (entJson.contains("transform")) {
            const auto& tj = entJson["transform"];
            forge::math::Transform t;
            t.position = JsonToVec3(tj["position"]);
            t.rotation = JsonToQuat(tj["rotation"]);
            t.scale = JsonToVec3(tj["scale"]);
            outRegistry.Emplace<forge::math::Transform>(e, t);
        }
        if (entJson.contains("meshRenderer")) {
            const auto& mj = entJson["meshRenderer"];
            MeshRendererComponent mr;
            mr.meshPath = mj.value("meshPath", "procedural:cube");
            mr.materialPreset = mj.value("materialPreset", "default");
            mr.albedoPath = mj.value("albedoPath", "");
            mr.normalPath = mj.value("normalPath", "");
            mr.metallicRoughnessPath = mj.value("metallicRoughnessPath", "");
            mr.aoPath = mj.value("aoPath", "");
            mr.emissivePath = mj.value("emissivePath", "");
            if (mj.contains("baseColor")) {
                mr.baseColor = JsonToVec4(mj["baseColor"]);
            }
            if (mj.contains("emissiveColor")) {
                mr.emissiveColor = JsonToVec3(mj["emissiveColor"]);
            }
            mr.metallic = mj.value("metallic", 0.1f);
            mr.roughness = mj.value("roughness", 0.5f);
            mr.aoStrength = mj.value("aoStrength", 1.0f);
            mr.uvScale = mj.value("uvScale", 1.0f);
            mr.castShadow = mj.value("castShadow", true);
            outRegistry.Emplace<MeshRendererComponent>(e, std::move(mr));
        }
        if (entJson.contains("light")) {
            const auto& lj = entJson["light"];
            LightComponent l;
            l.type = static_cast<LightType>(lj.value("type", 0));
            l.color = JsonToVec3(lj["color"]);
            l.intensity = lj.value("intensity", 3.0f);
            l.range = lj.value("range", 15.0f);
            l.innerConeDeg = lj.value("innerConeDeg", 20.0f);
            l.outerConeDeg = lj.value("outerConeDeg", 35.0f);
            l.castShadow = lj.value("castShadow", true);
            outRegistry.Emplace<LightComponent>(e, l);
        }
        if (entJson.contains("camera")) {
            const auto& cj = entJson["camera"];
            CameraComponent c;
            c.fovDegrees = cj["fovDegrees"].get<float>();
            c.nearClip = cj["nearClip"].get<float>();
            c.farClip = cj["farClip"].get<float>();
            c.primary = cj["primary"].get<bool>();
            outRegistry.Emplace<CameraComponent>(e, c);
        }
    }

    for (const auto& [child, oldParentId] : pendingParents) {
        if (const auto it = idMap.find(oldParentId); it != idMap.end()) {
            SetEntityParent(outRegistry, child, it->second);
        }
    }
    return true;
}

bool SceneSerializer::SaveToFile(const std::filesystem::path& path,
                                 const forge::ecs::Registry& registry) {
    return forge::platform::FileSystem::WriteTextFile(path, SerializeToJson(registry));
}

bool SceneSerializer::LoadFromFile(const std::filesystem::path& path,
                                   forge::ecs::Registry& outRegistry) {
    auto text = forge::platform::FileSystem::ReadTextFile(path);
    if (!text.has_value()) {
        return false;
    }
    return DeserializeFromJson(*text, outRegistry);
}

} // namespace forge::assets
