// ============================================================================
//  pathfinding.cpp - A*
// ============================================================================
#include "core/pathfinding.h"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <queue>
#include <utility>

namespace rts
{

namespace
{

constexpr int kStraight = 10;
constexpr int kDiagonal = 14;

int Heuristic(int x, int y, TileCoord goal)
{
    const int dx = std::abs(x - goal.x);
    const int dy = std::abs(y - goal.y);
    return kStraight * std::max(dx, dy) + (kDiagonal - kStraight) * std::min(dx, dy);
}

} // namespace

PathResult FindPath(const TileMap& map, Vector2 start, Vector2 goal, float radius)
{
    PathResult result;
    if (!map.Enabled())
    {
        result.points  = { goal };
        result.reached = true;
        return result;
    }

    const Vector2   safeStart = NearestPassable(map, start, radius);
    const Vector2   safeGoal  = NearestPassable(map, goal, radius);
    const TileCoord from      = map.TileAt(safeStart);
    const TileCoord to        = map.TileAt(safeGoal);
    const int       width     = map.width;
    const int       cells     = map.width * map.height;

    std::vector<int> cost(cells, -1);
    std::vector<int> parent(cells, -1);
    std::vector<char> closed(cells, 0);

    // (f, 인덱스): f가 같으면 인덱스가 작은 것부터라서 결과가 항상 같다
    using Node = std::pair<int, int>;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;

    const int startIndex = from.y * width + from.x;
    const int goalIndex  = to.y * width + to.x;
    cost[startIndex]     = 0;
    open.push({ Heuristic(from.x, from.y, to), startIndex });

    int best  = startIndex;
    int bestH = Heuristic(from.x, from.y, to);

    while (!open.empty())
    {
        const int current = open.top().second;
        open.pop();
        if (closed[current]) continue;
        closed[current] = 1;

        const int cx = current % width;
        const int cy = current / width;
        const int h  = Heuristic(cx, cy, to);
        if (h < bestH) { bestH = h; best = current; }
        if (current == goalIndex) break;

        for (int dy = -1; dy <= 1; ++dy)
        {
            for (int dx = -1; dx <= 1; ++dx)
            {
                if (dx == 0 && dy == 0) continue;
                const int nx = cx + dx;
                const int ny = cy + dy;
                if (!map.Passable(nx, ny)) continue;
                if (dx != 0 && dy != 0 && (!map.Passable(cx + dx, cy) || !map.Passable(cx, cy + dy))) continue;

                // 절벽은 넘지 못한다. 대각선은 끼고 도는 두 칸까지 모두 올라갈 수 있어야 한다.
                if (map.StepBlocked(cx, cy, nx, ny)) continue;
                if (dx != 0 && dy != 0 &&
                    (map.StepBlocked(cx, cy, cx + dx, cy) || map.StepBlocked(cx, cy, cx, cy + dy)))
                    continue;

                const int next = ny * width + nx;
                // 경사를 오르내리면 더 비싸다 — 평지로 돌아갈 수 있으면 그쪽을 고른다
                const int climb = std::abs(map.LevelAt(nx, ny) - map.LevelAt(cx, cy));
                const int step  = (dx != 0 && dy != 0) ? kDiagonal : kStraight;
                const int g     = cost[current] + step +
                                  static_cast<int>(step * climb * (SLOPE_COST - 1.0f));
                if (closed[next] || (cost[next] >= 0 && cost[next] <= g)) continue;

                cost[next]   = g;
                parent[next] = current;
                open.push({ g + Heuristic(nx, ny, to), next });
            }
        }
    }

    result.reached = closed[goalIndex] != 0;
    const int end  = result.reached ? goalIndex : best;

    std::vector<Vector2> raw;
    for (int i = end; i != startIndex && i >= 0; i = parent[i])
    {
        raw.push_back(map.CenterOf(TileCoord{ i % width, i / width }));
    }
    std::reverse(raw.begin(), raw.end());
    if (result.reached)
    {
        if (raw.empty()) raw.push_back(safeGoal);
        else raw.back() = safeGoal;
    }
    else if (raw.empty())
    {
        raw.push_back(map.CenterOf(TileCoord{ end % width, end / width }));
    }

    // 직선으로 갈 수 있는 중간 지점은 건너뛴다
    Vector2     anchor = start;
    std::size_t i      = 0;
    while (i < raw.size())
    {
        std::size_t far = i;
        while (far + 1 < raw.size() && LineClear(map, anchor, raw[far + 1], radius)) ++far;
        result.points.push_back(raw[far]);
        anchor = raw[far];
        i      = far + 1;
    }
    return result;
}

} // namespace rts
