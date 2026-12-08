#pragma once

#include "forge/core/Math.hpp"

#include <cstdint>
#include <vector>

namespace forge::gameplay {

/// @brief 2D grid A* pathfinder for platformer/top-down AI.
class GridPathfinder {
public:
    GridPathfinder(int width, int height);

    void SetBlocked(int x, int y, bool blocked);
    [[nodiscard]] bool IsBlocked(int x, int y) const;

    [[nodiscard]] std::vector<forge::math::IVec2> FindPath(const forge::math::IVec2& start,
                                                           const forge::math::IVec2& goal) const;

private:
    int m_width{0};
    int m_height{0};
    std::vector<std::uint8_t> m_blocked;
};

} // namespace forge::gameplay
