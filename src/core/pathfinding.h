// ============================================================================
//  pathfinding.h - 타일 격자 A* (8방향, 모서리 가로지르기 금지, 정수 비용)
// ============================================================================
#pragma once

#include "core/tilemap.h"

#include <vector>

namespace rts
{

struct PathResult
{
    std::vector<Vector2> points;          // 차례로 갈 지점 (시작점 제외, 마지막이 실제 도착점)
    bool                 reached = false; // false면 목적지에 갈 수 없어 가장 가까운 곳까지의 경로
};

// radius: 직선 구간을 합칠 때 쓰는 유닛 반지름
PathResult FindPath(const TileMap& map, Vector2 start, Vector2 goal, float radius);

} // namespace rts
