// ============================================================================
//  spatial_grid.h - 균일 격자(spatial hash) 이웃 검색
//
//  유닛을 cellSize 칸에 나눠 담고 주변 3x3 칸만 살펴서, 모든 쌍을 보는 O(n^2)를
//  밀도가 일정할 때 O(n)으로 줄인다. 맵 크기 제한이 없도록 칸 좌표를 해시한다.
// ============================================================================
#pragma once

#include "core/unit.h"

#include <cstdint>
#include <vector>

namespace rts
{

class SpatialGrid
{
public:
    // 살아 있는 유닛을 칸에 담는다. 거리가 cellSize 이하인 쌍은 Query로 반드시 찾아진다.
    void Build(const std::vector<Unit>& units, float cellSize);

    // 유닛 index 주변 3x3 칸의 유닛 중 인덱스가 더 큰 것을 오름차순으로 out에 담는다.
    // (순서를 고정해야 float 누적 결과가 해시 배치와 무관하게 같아진다)
    void Query(int index, std::vector<int>& out) const;

    // position 주변 3x3 칸의 모든 유닛을 인덱스 오름차순으로 out에 담는다.
    void Around(Vector2 position, std::vector<int>& out) const;

private:
    struct Cell
    {
        std::int32_t x = 0;
        std::int32_t y = 0;
    };

    std::size_t BucketOf(Cell c) const;

    std::vector<int>  heads_; // 버킷별 첫 유닛 인덱스 (-1 = 없음)
    std::vector<int>  next_;  // 같은 버킷의 다음 유닛
    std::vector<Cell> cells_; // 유닛별 칸 좌표
    float             cellSize_ = 1.0f;
};

} // namespace rts
