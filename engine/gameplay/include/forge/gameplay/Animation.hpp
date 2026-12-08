#pragma once

#include "forge/assets/AssetTypes.hpp"
#include "forge/core/Ecs.hpp"
#include "forge/core/Math.hpp"

#include <string>
#include <vector>

namespace forge::gameplay {

struct SkinnedAnimatorComponent {
    std::vector<forge::assets::SkeletonJoint> joints;
    std::vector<forge::assets::AnimationClip> clips;
    std::size_t activeClip{0};
    float time{0.0f};
    float speed{1.0f};
    bool playing{true};
    bool loop{true};
    std::vector<forge::math::Mat4> boneMatrices;
};

class AnimationSystem {
public:
    static void Update(float dt, forge::ecs::Registry& registry);

    /// @brief Creates an articulated humanoid mesh with 7 skeletal joints and Walk/Wave clips.
    [[nodiscard]] static forge::assets::GltfModelAsset CreateProceduralSkinnedCharacter();
};

} // namespace forge::gameplay
