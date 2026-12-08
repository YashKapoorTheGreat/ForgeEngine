#include "forge/gameplay/Pathfinding.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace forge::gameplay {

GridPathfinder::GridPathfinder(int width, int height)
    : m_width(width),
      m_height(height),
      m_blocked(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0) {}

void GridPathfinder::SetBlocked(int x, int y, bool blocked) {
    if (x >= 0 && x < m_width && y >= 0 && y < m_height) {
        m_blocked[static_cast<std::size_t>(y * m_width + x)] = blocked ? 1 : 0;
    }
}

bool GridPathfinder::IsBlocked(int x, int y) const {
    if (x < 0 || x >= m_width || y < 0 || y >= m_height) {
        return true;
    }
    return m_blocked[static_cast<std::size_t>(y * m_width + x)] != 0;
}

std::vector<forge::math::IVec2> GridPathfinder::FindPath(const forge::math::IVec2& start,
                                                         const forge::math::IVec2& goal) const {
    if (IsBlocked(start.x, start.y) || IsBlocked(goal.x, goal.y)) {
        return {};
    }

    const int total = m_width * m_height;
    std::vector<int> gScore(static_cast<std::size_t>(total), std::numeric_limits<int>::max());
    std::vector<int> parent(static_cast<std::size_t>(total), -1);

    auto idx = [this](int x, int y) { return y * m_width + x; };
    auto heur = [](const forge::math::IVec2& a, const forge::math::IVec2& b) {
        return std::abs(a.x - b.x) + std::abs(a.y - b.y);
    };

    struct Node {
        int f;
        int index;
        bool operator>(const Node& o) const { return f > o.f; }
    };
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;

    const int startIdx = idx(start.x, start.y);
    const int goalIdx = idx(goal.x, goal.y);
    gScore[static_cast<std::size_t>(startIdx)] = 0;
    open.push({heur(start, goal), startIdx});

    constexpr int dx[4] = {1, -1, 0, 0};
    constexpr int dy[4] = {0, 0, 1, -1};

    while (!open.empty()) {
        const Node cur = open.top();
        open.pop();
        if (cur.index == goalIdx) {
            std::vector<forge::math::IVec2> path;
            for (int c = goalIdx; c != -1; c = parent[static_cast<std::size_t>(c)]) {
                path.push_back({c % m_width, c / m_width});
            }
            std::reverse(path.begin(), path.end());
            return path;
        }
        const int cx = cur.index % m_width;
        const int cy = cur.index / m_width;

        for (int d = 0; d < 4; ++d) {
            const int nx = cx + dx[d];
            const int ny = cy + dy[d];
            if (IsBlocked(nx, ny)) {
                continue;
            }
            const int nIdx = idx(nx, ny);
            const int tentative = gScore[static_cast<std::size_t>(cur.index)] + 1;
            if (tentative < gScore[static_cast<std::size_t>(nIdx)]) {
                parent[static_cast<std::size_t>(nIdx)] = cur.index;
                gScore[static_cast<std::size_t>(nIdx)] = tentative;
                open.push({tentative + heur({nx, ny}, goal), nIdx});
            }
        }
    }
    return {};
}

} // namespace forge::gameplay
