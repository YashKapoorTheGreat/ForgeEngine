#include "forge/gameplay/CharacterMotor.hpp"

#include <algorithm>
#include <cmath>

namespace forge::gameplay {

void CharacterMotor::SetPosition(const forge::math::Vec3& pos) {
    m_position = pos;
    m_prevPosition = pos;
}

bool CharacterMotor::CollidesAt(const forge::math::Vec3& footPos,
                                const CharacterMotorConfig& cfg,
                                const CharacterWorldQuery& world) const {
    if (world.isSolidAabb) {
        const forge::math::Vec3 mn{footPos.x - cfg.radius, footPos.y + 0.01f,
                                   footPos.z - cfg.radius};
        const forge::math::Vec3 mx{footPos.x + cfg.radius, footPos.y + cfg.height - 0.01f,
                                   footPos.z + cfg.radius};
        if (world.isSolidAabb(mn, mx)) {
            return true;
        }
    }
    return false;
}

bool CharacterMotor::MoveHorizontal(forge::math::Vec3& pos,
                                    float dx,
                                    float dz,
                                    const CharacterMotorConfig& cfg,
                                    const CharacterWorldQuery& world) {
    bool blockedAny = false;
    if (world.isSolidAabb) {
        // Axis-separated slide prevents wall sticking on orthogonal and angled corners
        forge::math::Vec3 candX = pos + forge::math::Vec3(dx, 0.0f, 0.0f);
        if (!CollidesAt(candX, cfg, world)) {
            pos.x = candX.x;
        } else {
            m_velocity.x = 0.0f;
            blockedAny = true;
        }

        forge::math::Vec3 candZ = pos + forge::math::Vec3(0.0f, 0.0f, dz);
        if (!CollidesAt(candZ, cfg, world)) {
            pos.z = candZ.z;
        } else {
            m_velocity.z = 0.0f;
            blockedAny = true;
        }
        return !blockedAny;
    }

    if (world.raycast) {
        const forge::math::Vec3 delta{dx, 0.0f, dz};
        const float dist = glm::length(delta);
        if (dist > 1e-6f) {
            const forge::math::Vec3 dir = delta / dist;
            const forge::math::Vec3 waist{pos.x, pos.y + cfg.height * 0.45f, pos.z};
            const auto hit = world.raycast(waist, dir, dist + cfg.radius);
            if (hit.hit && hit.fraction * (dist + cfg.radius) < dist + cfg.radius) {
                // Project remaining velocity cleanly along wall tangent (zero sticking)
                const float maxAllowed = std::max(0.0f, hit.fraction * (dist + cfg.radius) - cfg.radius);
                pos += dir * maxAllowed;
                const forge::math::Vec3 horizN =
                    glm::normalize(forge::math::Vec3(hit.normal.x, 0.0f, hit.normal.z));
                if (std::isfinite(horizN.x)) {
                    const float vn = glm::dot(forge::math::Vec3(m_velocity.x, 0.0f, m_velocity.z), horizN);
                    if (vn < 0.0f) {
                        m_velocity.x -= horizN.x * vn;
                        m_velocity.z -= horizN.z * vn;
                    }
                }
                return false;
            }
        }
        pos += delta;
        return true;
    }

    pos.x += dx;
    pos.z += dz;
    return true;
}

CharacterStepResult CharacterMotor::Step(float dt,
                                         const CharacterMotorInput& input,
                                         const CharacterMotorConfig& cfg,
                                         const CharacterWorldQuery& world) {
    CharacterStepResult out;
    if (dt <= 0.0f) {
        out.grounded = m_grounded;
        return out;
    }

    m_prevPosition = m_position;
    const bool wasGrounded = m_grounded;

    // 1. Update coyote & jump buffer timers
    if (m_grounded) {
        m_coyoteTimer = cfg.coyoteTimeSec;
    } else {
        m_coyoteTimer = std::max(0.0f, m_coyoteTimer - dt);
    }

    if (input.jumpPressed) {
        m_jumpBufferTimer = cfg.jumpBufferSec;
    } else {
        m_jumpBufferTimer = std::max(0.0f, m_jumpBufferTimer - dt);
    }

    // 2. Compute world-space wish direction & horizontal acceleration/deceleration
    const forge::math::Vec3 fwd{std::sin(input.yawRad), 0.0f, -std::cos(input.yawRad)};
    const forge::math::Vec3 right{std::cos(input.yawRad), 0.0f, std::sin(input.yawRad)};
    forge::math::Vec2 wish = input.moveWish;
    const float wishMag = glm::length(wish);
    if (wishMag > 1.0f) {
        wish /= wishMag;
    }

    const forge::math::Vec3 wishDir3 = right * wish.x + fwd * wish.y;
    const float targetSpeed =
        (input.sprint ? cfg.sprintSpeed : cfg.walkSpeed) * std::min(1.0f, wishMag);
    const forge::math::Vec2 targetVel{wishDir3.x * targetSpeed, wishDir3.z * targetSpeed};
    forge::math::Vec2 curHoriz{m_velocity.x, m_velocity.z};

    if (m_grounded) {
        const float rate = (wishMag > 0.01f) ? cfg.groundAccel : cfg.groundDecel;
        const forge::math::Vec2 diff = targetVel - curHoriz;
        const float dLen = glm::length(diff);
        const float maxStep = rate * dt;
        curHoriz += (dLen > maxStep && dLen > 1e-5f) ? (diff / dLen) * maxStep : diff;
    } else {
        if (wishMag > 0.01f) {
            const forge::math::Vec2 airDiff = targetVel - curHoriz;
            const float dLen = glm::length(airDiff);
            const float maxStep = cfg.airAccel * cfg.airControl * dt;
            curHoriz += (dLen > maxStep && dLen > 1e-5f) ? (airDiff / dLen) * maxStep : airDiff;
        } else {
            const float drag = std::max(0.0f, 1.0f - cfg.airDrag * dt);
            curHoriz *= drag;
        }
    }
    m_velocity.x = curHoriz.x;
    m_velocity.z = curHoriz.y;

    // 3. Consume coyote + jump buffer cleanly
    if (m_jumpBufferTimer > 0.0f && m_coyoteTimer > 0.0f) {
        m_velocity.y = cfg.jumpVelocity;
        m_grounded = false;
        m_coyoteTimer = 0.0f;
        m_jumpBufferTimer = 0.0f;
        out.jumped = true;
    }

    // 4. Gravity + optional variable jump release cut
    float grav = cfg.gravity;
    if (cfg.variableJumpCut && !input.jumpHeld && m_velocity.y > cfg.jumpVelocity * 0.35f) {
        grav *= 1.85f;
    }
    m_velocity.y = std::max(-cfg.maxFallSpeed, m_velocity.y - grav * dt);

    // 5. Horizontal move with automatic stair/slab step-up
    const float dx = m_velocity.x * dt;
    const float dz = m_velocity.z * dt;
    forge::math::Vec3 tryPos = m_position;
    if (!MoveHorizontal(tryPos, dx, dz, cfg, world) &&
        (m_grounded || m_coyoteTimer > 0.0f) && cfg.stepHeight > 0.01f &&
        world.isSolidAabb) {
        // Attempt stepping up onto a slab/stair up to cfg.stepHeight
        forge::math::Vec3 stepCandidate = m_position + forge::math::Vec3(0.0f, cfg.stepHeight, 0.0f);
        if (!CollidesAt(stepCandidate, cfg, world)) {
            const forge::math::Vec3 savedVel = m_velocity;
            forge::math::Vec3 steppedHoriz = stepCandidate;
            m_velocity = savedVel;
            if (MoveHorizontal(steppedHoriz, dx, dz, cfg, world)) {
                // Snap back down onto step top cleanly (binary step down in 6 iterations)
                float dropLo = 0.0f;
                float dropHi = cfg.stepHeight;
                for (int iter = 0; iter < 6; ++iter) {
                    const float mid = (dropLo + dropHi) * 0.5f;
                    if (!CollidesAt(steppedHoriz - forge::math::Vec3(0.0f, mid, 0.0f), cfg, world)) {
                        dropLo = mid;
                    } else {
                        dropHi = mid;
                    }
                }
                const forge::math::Vec3 landedPos =
                    steppedHoriz - forge::math::Vec3(0.0f, dropLo, 0.0f);
                // Verify resting on solid ground under step
                if (CollidesAt(landedPos - forge::math::Vec3(0.0f, 0.06f, 0.0f), cfg, world)) {
                    tryPos = landedPos;
                    m_velocity.y = std::max(0.0f, savedVel.y);
                    out.steppedUp = true;
                }
            }
        }
    }
    m_position = tryPos;

    // 6. Vertical integration, floor/ceiling AABB collision & slope support
    const float dy = m_velocity.y * dt;
    if (world.isSolidAabb) {
        const forge::math::Vec3 nextY = m_position + forge::math::Vec3(0.0f, dy, 0.0f);
        if (!CollidesAt(nextY, cfg, world)) {
            m_position.y = nextY.y;
            m_grounded = false;
        } else {
            if (dy < 0.0f) {
                // Binary search exact floor contact within 1mm to prevent vertical jitter
                float ok = 0.0f;
                float bad = dy;
                for (int i = 0; i < 6; ++i) {
                    const float mid = (ok + bad) * 0.5f;
                    if (!CollidesAt(m_position + forge::math::Vec3(0.0f, mid, 0.0f), cfg, world)) {
                        ok = mid;
                    } else {
                        bad = mid;
                    }
                }
                m_position.y += ok;
                m_grounded = true;
                m_velocity.y = 0.0f;
            } else {
                m_velocity.y = 0.0f;
            }
        }
        // Check resting contact 2cm below feet if just stepped horizontally
        if (!m_grounded && m_velocity.y <= 0.0f &&
            CollidesAt(m_position - forge::math::Vec3(0.0f, 0.025f, 0.0f), cfg, world)) {
            m_grounded = true;
            m_velocity.y = 0.0f;
        }
    } else if (world.raycast) {
        m_position.y += dy;
        const float minSlopeY = std::cos(forge::math::Radians(cfg.maxSlopeDeg));
        const float probeStart = m_position.y + cfg.stepHeight + 0.05f;
        const float probeDist = cfg.stepHeight + 0.14f + std::max(0.0f, -dy);
        const auto hit = world.raycast({m_position.x, probeStart, m_position.z},
                                       {0.0f, -1.0f, 0.0f}, probeDist);
        if (hit.hit && m_velocity.y <= 0.0f && m_position.y <= hit.point.y + 0.06f) {
            if (hit.normal.y >= minSlopeY) {
                m_position.y = hit.point.y;
                m_velocity.y = 0.0f;
                m_grounded = true;
            } else {
                // Steep slope sliding
                m_position.y = hit.point.y;
                m_velocity.x += hit.normal.x * cfg.gravity * dt * 0.65f;
                m_velocity.z += hit.normal.z * cfg.gravity * dt * 0.65f;
                m_velocity.y = std::min(0.0f, m_velocity.y);
                m_grounded = false;
            }
        } else {
            m_grounded = false;
        }
    } else {
        m_position.y += dy;
        if (m_position.y <= 0.0f) {
            m_position.y = 0.0f;
            m_velocity.y = 0.0f;
            m_grounded = true;
        } else {
            m_grounded = false;
        }
    }

    out.grounded = m_grounded;
    out.landed = (!wasGrounded && m_grounded);
    out.planarSpeed = std::sqrt(m_velocity.x * m_velocity.x + m_velocity.z * m_velocity.z);
    return out;
}

} // namespace forge::gameplay
