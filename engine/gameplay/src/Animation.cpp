#include "forge/gameplay/Animation.hpp"

#include <algorithm>
#include <cmath>

namespace forge::gameplay {

namespace {

forge::math::Vec3 SampleVec3(const std::vector<forge::assets::AnimationKeyframeVec3>& keys,
                             float t,
                             const forge::math::Vec3& fallback) {
    if (keys.empty()) {
        return fallback;
    }
    if (keys.size() == 1 || t <= keys.front().time) {
        return keys.front().value;
    }
    if (t >= keys.back().time) {
        return keys.back().value;
    }
    for (std::size_t i = 0; i + 1 < keys.size(); ++i) {
        if (t >= keys[i].time && t <= keys[i + 1].time) {
            const float span = std::max(keys[i + 1].time - keys[i].time, 1e-5f);
            const float alpha = (t - keys[i].time) / span;
            return glm::mix(keys[i].value, keys[i + 1].value, alpha);
        }
    }
    return keys.back().value;
}

forge::math::Quat SampleQuat(const std::vector<forge::assets::AnimationKeyframeQuat>& keys,
                             float t,
                             const forge::math::Quat& fallback) {
    if (keys.empty()) {
        return fallback;
    }
    if (keys.size() == 1 || t <= keys.front().time) {
        return keys.front().value;
    }
    if (t >= keys.back().time) {
        return keys.back().value;
    }
    for (std::size_t i = 0; i + 1 < keys.size(); ++i) {
        if (t >= keys[i].time && t <= keys[i + 1].time) {
            const float span = std::max(keys[i + 1].time - keys[i].time, 1e-5f);
            const float alpha = (t - keys[i].time) / span;
            return glm::normalize(glm::slerp(keys[i].value, keys[i + 1].value, alpha));
        }
    }
    return keys.back().value;
}

void AppendSkinnedBox(forge::assets::MeshData& mesh,
                      const forge::math::Vec3& center,
                      const forge::math::Vec3& halfExtents,
                      int jointIndex,
                      const forge::math::Vec4& color) {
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
        const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());

        auto makeV = [&](float sx, float sy, float u, float vCoord) {
            forge::assets::Vertex vert;
            vert.position = center + (n + t * sx + b * sy) * halfExtents;
            vert.normal = n;
            vert.uv = {u, vCoord};
            vert.color = color;
            vert.tangent = {t, 1.0f};
            vert.joints = {jointIndex, 0, 0, 0};
            vert.weights = {1.0f, 0.0f, 0.0f, 0.0f};
            return vert;
        };

        mesh.vertices.push_back(makeV(-1.0f, -1.0f, 0.0f, 0.0f));
        mesh.vertices.push_back(makeV(1.0f, -1.0f, 1.0f, 0.0f));
        mesh.vertices.push_back(makeV(1.0f, 1.0f, 1.0f, 1.0f));
        mesh.vertices.push_back(makeV(-1.0f, 1.0f, 0.0f, 1.0f));
        mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
}

} // namespace

void AnimationSystem::Update(float dt, forge::ecs::Registry& registry) {
    auto view = registry.View<SkinnedAnimatorComponent>();
    for (auto [entity, anim] : view.each()) {
        if (anim.joints.empty()) {
            continue;
        }
        const std::size_t jCount = anim.joints.size();
        std::vector<forge::math::Transform> poses(jCount);
        for (std::size_t i = 0; i < jCount; ++i) {
            poses[i] = anim.joints[i].bindPose;
        }

        if (!anim.clips.empty() && anim.activeClip < anim.clips.size()) {
            const auto& clip = anim.clips[anim.activeClip];
            if (anim.playing && clip.duration > 0.001f) {
                anim.time += dt * anim.speed;
                if (anim.loop) {
                    anim.time = std::fmod(anim.time, clip.duration);
                } else {
                    anim.time = std::min(anim.time, clip.duration);
                }
            }
            for (const auto& ch : clip.channels) {
                if (ch.jointIndex < 0 || static_cast<std::size_t>(ch.jointIndex) >= jCount) {
                    continue;
                }
                auto& p = poses[static_cast<std::size_t>(ch.jointIndex)];
                p.position = SampleVec3(ch.translations, anim.time, p.position);
                p.rotation = SampleQuat(ch.rotations, anim.time, p.rotation);
                p.scale = SampleVec3(ch.scales, anim.time, p.scale);
            }
        }

        std::vector<forge::math::Mat4> globals(jCount, forge::math::Mat4(1.0f));
        anim.boneMatrices.resize(jCount, forge::math::Mat4(1.0f));
        for (std::size_t i = 0; i < jCount; ++i) {
            const forge::math::Mat4 local = poses[i].ToMatrix();
            const int parent = anim.joints[i].parentIndex;
            globals[i] = (parent >= 0 && static_cast<std::size_t>(parent) < i)
                             ? globals[static_cast<std::size_t>(parent)] * local
                             : local;
            anim.boneMatrices[i] = globals[i] * anim.joints[i].inverseBindMatrix;
        }
    }
}

forge::assets::GltfModelAsset AnimationSystem::CreateProceduralSkinnedCharacter() {
    forge::assets::GltfModelAsset asset;
    asset.mesh.hasSkin = true;

    // 7 joints: 0=Pelvis, 1=Torso, 2=Head, 3=LeftArm, 4=RightArm, 5=LeftLeg, 6=RightLeg
    auto addJoint = [&](const std::string& name, int parent, forge::math::Vec3 bindPos,
                        forge::math::Vec3 worldBindPos) {
        forge::assets::SkeletonJoint j;
        j.name = name;
        j.parentIndex = parent;
        j.bindPose.position = bindPos;
        j.inverseBindMatrix = glm::translate(forge::math::Mat4(1.0f), -worldBindPos);
        asset.joints.push_back(j);
    };

    addJoint("Pelvis", -1, {0.0f, 0.9f, 0.0f}, {0.0f, 0.9f, 0.0f});
    addJoint("Torso", 0, {0.0f, 0.45f, 0.0f}, {0.0f, 1.35f, 0.0f});
    addJoint("Head", 1, {0.0f, 0.45f, 0.0f}, {0.0f, 1.80f, 0.0f});
    addJoint("LeftArm", 1, {-0.38f, 0.15f, 0.0f}, {-0.38f, 1.50f, 0.0f});
    addJoint("RightArm", 1, {0.38f, 0.15f, 0.0f}, {0.38f, 1.50f, 0.0f});
    addJoint("LeftLeg", 0, {-0.16f, -0.05f, 0.0f}, {-0.16f, 0.85f, 0.0f});
    addJoint("RightLeg", 0, {0.16f, -0.05f, 0.0f}, {0.16f, 0.85f, 0.0f});

    AppendSkinnedBox(asset.mesh, {0.0f, 0.9f, 0.0f}, {0.22f, 0.14f, 0.14f}, 0,
                     {0.25f, 0.30f, 0.40f, 1.0f});
    AppendSkinnedBox(asset.mesh, {0.0f, 1.35f, 0.0f}, {0.25f, 0.32f, 0.16f}, 1,
                     {0.18f, 0.55f, 0.88f, 1.0f});
    AppendSkinnedBox(asset.mesh, {0.0f, 1.82f, 0.0f}, {0.17f, 0.18f, 0.17f}, 2,
                     {0.92f, 0.78f, 0.65f, 1.0f});
    AppendSkinnedBox(asset.mesh, {-0.38f, 1.25f, 0.0f}, {0.09f, 0.30f, 0.09f}, 3,
                     {0.18f, 0.55f, 0.88f, 1.0f});
    AppendSkinnedBox(asset.mesh, {0.38f, 1.25f, 0.0f}, {0.09f, 0.30f, 0.09f}, 4,
                     {0.18f, 0.55f, 0.88f, 1.0f});
    AppendSkinnedBox(asset.mesh, {-0.16f, 0.42f, 0.0f}, {0.10f, 0.42f, 0.11f}, 5,
                     {0.20f, 0.22f, 0.28f, 1.0f});
    AppendSkinnedBox(asset.mesh, {0.16f, 0.42f, 0.0f}, {0.10f, 0.42f, 0.11f}, 6,
                     {0.20f, 0.22f, 0.28f, 1.0f});

    asset.mesh.RecalculateBounds();

    // Walk & Wave Clip (1.2s loop)
    forge::assets::AnimationClip walk;
    walk.name = "Walk";
    walk.duration = 1.2f;

    auto makeSwing = [](int jIdx, float maxDeg, float phaseOffset) {
        forge::assets::JointAnimationChannel ch;
        ch.jointIndex = jIdx;
        constexpr int kSteps = 8;
        for (int i = 0; i <= kSteps; ++i) {
            const float t = (static_cast<float>(i) / kSteps) * 1.2f;
            const float a = std::sin((static_cast<float>(i) / kSteps) * 2.0f * forge::math::kPi +
                                     phaseOffset) *
                            forge::math::Radians(maxDeg);
            ch.rotations.push_back({t, glm::angleAxis(a, forge::math::Vec3(1, 0, 0))});
        }
        return ch;
    };

    forge::assets::JointAnimationChannel pelvisBob;
    pelvisBob.jointIndex = 0;
    for (int i = 0; i <= 8; ++i) {
        const float t = (static_cast<float>(i) / 8.0f) * 1.2f;
        const float bob = std::abs(std::sin((static_cast<float>(i) / 8.0f) * 2.0f * forge::math::kPi)) *
                          0.06f;
        pelvisBob.translations.push_back({t, {0.0f, 0.9f + bob, 0.0f}});
    }

    forge::assets::JointAnimationChannel headNod;
    headNod.jointIndex = 2;
    headNod.rotations.push_back({0.0f, glm::angleAxis(0.05f, forge::math::Vec3(0, 1, 0))});
    headNod.rotations.push_back({0.6f, glm::angleAxis(-0.08f, forge::math::Vec3(0, 1, 0))});
    headNod.rotations.push_back({1.2f, glm::angleAxis(0.05f, forge::math::Vec3(0, 1, 0))});

    walk.channels.push_back(pelvisBob);
    walk.channels.push_back(headNod);
    walk.channels.push_back(makeSwing(3, 32.0f, 0.0f));
    walk.channels.push_back(makeSwing(4, 32.0f, forge::math::kPi));
    walk.channels.push_back(makeSwing(5, 36.0f, forge::math::kPi));
    walk.channels.push_back(makeSwing(6, 36.0f, 0.0f));

    asset.animations.push_back(std::move(walk));
    return asset;
}

} // namespace forge::gameplay
