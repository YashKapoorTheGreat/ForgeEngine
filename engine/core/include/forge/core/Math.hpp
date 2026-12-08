#pragma once

#ifndef GLM_FORCE_RADIANS
#define GLM_FORCE_RADIANS
#endif
#ifndef GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#endif
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace forge::math {

using Vec2 = glm::vec2;
using Vec3 = glm::vec3;
using Vec4 = glm::vec4;
using IVec2 = glm::ivec2;
using IVec3 = glm::ivec3;
using IVec4 = glm::ivec4;
using Mat3 = glm::mat3;
using Mat4 = glm::mat4;
using Quat = glm::quat;

constexpr float kPi = 3.14159265358979323846f;

[[nodiscard]] inline float Radians(float degrees) {
    return glm::radians(degrees);
}

[[nodiscard]] inline float Degrees(float radians) {
    return glm::degrees(radians);
}

/// @brief Reversed-Z Vulkan perspective matrix (near -> 1.0, far -> 0.0, Y-flipped).
[[nodiscard]] inline Mat4 PerspectiveReversedZ(float fovYRadians,
                                               float aspect,
                                               float nearZ,
                                               float farZ) {
    const float safeAspect = std::max(0.001f, aspect);
    const float f = 1.0f / std::tan(fovYRadians * 0.5f);
    Mat4 m(0.0f);
    m[0][0] = f / safeAspect;
    m[1][1] = -f;
    m[2][3] = -1.0f;
    if (farZ <= nearZ) {
        m[2][2] = 0.0f;
        m[3][2] = nearZ;
    } else {
        const float denom = farZ - nearZ;
        m[2][2] = nearZ / denom;
        m[3][2] = (farZ * nearZ) / denom;
    }
    return m;
}

/// @brief Axis-Aligned Bounding Box.
struct AABB {
    Vec3 min{0.0f};
    Vec3 max{0.0f};

    [[nodiscard]] Vec3 Center() const { return (min + max) * 0.5f; }
    [[nodiscard]] Vec3 Extents() const { return (max - min) * 0.5f; }

    [[nodiscard]] bool Contains(const Vec3& point) const {
        return point.x >= min.x && point.x <= max.x && point.y >= min.y && point.y <= max.y &&
               point.z >= min.z && point.z <= max.z;
    }

    [[nodiscard]] bool Intersects(const AABB& other) const {
        return min.x <= other.max.x && max.x >= other.min.x && min.y <= other.max.y &&
               max.y >= other.min.y && min.z <= other.max.z && max.z >= other.min.z;
    }

    [[nodiscard]] AABB Transformed(const Mat4& m) const {
        AABB out{Vec3(std::numeric_limits<float>::max()),
                 Vec3(std::numeric_limits<float>::lowest())};
        for (int i = 0; i < 8; ++i) {
            const Vec3 corner{(i & 1) ? max.x : min.x, (i & 2) ? max.y : min.y,
                              (i & 4) ? max.z : min.z};
            const Vec3 tp = Vec3(m * Vec4(corner, 1.0f));
            out.min = glm::min(out.min, tp);
            out.max = glm::max(out.max, tp);
        }
        return out;
    }
};

struct Ray {
    Vec3 origin{0.0f};
    Vec3 direction{0.0f, 0.0f, -1.0f};
};

[[nodiscard]] inline std::optional<float> IntersectRayAABB(const Ray& ray, const AABB& box) {
    float tmin = 0.0f;
    float tmax = std::numeric_limits<float>::max();
    for (int i = 0; i < 3; ++i) {
        if (std::abs(ray.direction[i]) < 1e-6f) {
            if (ray.origin[i] < box.min[i] || ray.origin[i] > box.max[i]) {
                return std::nullopt;
            }
        } else {
            const float invD = 1.0f / ray.direction[i];
            float t1 = (box.min[i] - ray.origin[i]) * invD;
            float t2 = (box.max[i] - ray.origin[i]) * invD;
            if (t1 > t2) {
                std::swap(t1, t2);
            }
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax) {
                return std::nullopt;
            }
        }
    }
    return tmin;
}

/// @brief Standard TRS transform component.
struct Transform {
    Vec3 position{0.0f, 0.0f, 0.0f};
    Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    Vec3 scale{1.0f, 1.0f, 1.0f};

    [[nodiscard]] Mat4 ToMatrix() const {
        const Mat4 t = glm::translate(Mat4(1.0f), position);
        const Mat4 r = glm::mat4_cast(rotation);
        const Mat4 s = glm::scale(Mat4(1.0f), scale);
        return t * r * s;
    }

    static Transform FromMatrix(const Mat4& m) {
        Transform out;
        Vec3 skew;
        Vec4 persp;
        glm::decompose(m, out.scale, out.rotation, out.position, skew, persp);
        out.rotation = glm::normalize(out.rotation);
        return out;
    }
};

} // namespace forge::math
