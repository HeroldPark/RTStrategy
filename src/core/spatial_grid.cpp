// ============================================================================
//  spatial_grid.cpp - 균일 격자(spatial hash) 이웃 검색
// ============================================================================
#include "core/spatial_grid.h"

#include <algorithm>
#include <cmath>

namespace rts
{

std::size_t SpatialGrid::BucketOf(Cell c) const
{
    const std::uint32_t hash = static_cast<std::uint32_t>(c.x) * 73856093u
                             ^ static_cast<std::uint32_t>(c.y) * 19349663u;
    return hash & (heads_.size() - 1); // 버킷 수는 2의 거듭제곱
}

void SpatialGrid::Build(const std::vector<Unit>& units, float cellSize)
{
    cellSize_ = cellSize;
    std::size_t buckets = 16;
    while (buckets < units.size() * 2) buckets *= 2;

    heads_.assign(buckets, -1);
    next_.assign(units.size(), -1);
    cells_.assign(units.size(), Cell{});

    for (int i = 0; i < static_cast<int>(units.size()); ++i)
    {
        const Unit& u = units[i];
        if (!u.alive) continue;

        cells_[i] = Cell{ static_cast<std::int32_t>(std::floor(u.position.x / cellSize)),
                          static_cast<std::int32_t>(std::floor(u.position.y / cellSize)) };
        const std::size_t b = BucketOf(cells_[i]);
        next_[i]  = heads_[b];
        heads_[b] = i;
    }
}

void SpatialGrid::Query(int index, std::vector<int>& out) const
{
    out.clear();
    const Cell center = cells_[index];

    for (int dy = -1; dy <= 1; ++dy)
    {
        for (int dx = -1; dx <= 1; ++dx)
        {
            const Cell c{ center.x + dx, center.y + dy };
            for (int j = heads_[BucketOf(c)]; j >= 0; j = next_[j])
            {
                // 해시가 겹친 다른 칸의 유닛은 걸러낸다 (중복 방문 방지)
                if (j > index && cells_[j].x == c.x && cells_[j].y == c.y) out.push_back(j);
            }
        }
    }

    std::sort(out.begin(), out.end());
}

void SpatialGrid::Around(Vector2 position, std::vector<int>& out) const
{
    out.clear();
    const Cell center{ static_cast<std::int32_t>(std::floor(position.x / cellSize_)),
                       static_cast<std::int32_t>(std::floor(position.y / cellSize_)) };
    for (int dy = -1; dy <= 1; ++dy)
    {
        for (int dx = -1; dx <= 1; ++dx)
        {
            const Cell c{ center.x + dx, center.y + dy };
            for (int j = heads_[BucketOf(c)]; j >= 0; j = next_[j])
            {
                if (cells_[j].x == c.x && cells_[j].y == c.y) out.push_back(j);
            }
        }
    }
    std::sort(out.begin(), out.end());
}

} // namespace rts
