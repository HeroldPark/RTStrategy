// ============================================================================
//  visibility.cpp - 팀별 타일 시야 계산
// ============================================================================
#include "core/visibility.h"

#include <algorithm>

namespace rts
{

namespace
{

bool Lookup(const World& world, const std::vector<std::uint8_t>& tiles, Vector2 position)
{
    const TileCoord t = world.map.TileAt(position);
    if (!world.map.InBounds(t.x, t.y) || tiles.empty()) return false;
    return tiles[t.y * world.map.width + t.x] != 0;
}

bool Unfogged(const World& world, int team) { return !world.fog || !world.map.Enabled() || team == TEAM_NEUTRAL; }

} // namespace

void UpdateVisibility(World& world)
{
    if (!world.fog || !world.map.Enabled()) return;

    const TileMap&    map   = world.map;
    const std::size_t cells = static_cast<std::size_t>(map.width * map.height);
    for (int i = 0; i < 2; ++i)
    {
        world.visible[i].assign(cells, 0);
        world.explored[i].resize(cells, 0);
    }

    for (const Unit& u : world.units)
    {
        if (!u.alive || u.team == TEAM_NEUTRAL) continue;

        const int       side   = u.team - 1;
        const Vector2   ground = XY(u.position);

        // 고지대에 선 개체는 더 멀리 본다 (단계당 HIGH_GROUND_SIGHT배, 2단계까지만 반영)
        const TileCoord own   = map.TileAt(ground);
        const int       steps = std::min(map.LevelAt(own.x, own.y), 2);
        float           radius = StatsOf(u.kind).sight;
        for (int n = 0; n < steps; ++n) radius *= HIGH_GROUND_SIGHT;

        const TileCoord lo = map.TileAt(Vector2{ ground.x - radius, ground.y - radius });
        const TileCoord hi = map.TileAt(Vector2{ ground.x + radius, ground.y + radius });
        for (int y = std::max(lo.y, 0); y <= std::min(hi.y, map.height - 1); ++y)
        {
            for (int x = std::max(lo.x, 0); x <= std::min(hi.x, map.width - 1); ++x)
            {
                if (LengthSq(Vec2Sub(map.CenterOf(TileCoord{ x, y }), ground)) > radius * radius) continue;
                world.visible[side][y * map.width + x]  = 1;
                world.explored[side][y * map.width + x] = 1;
            }
        }
    }
}

bool IsVisibleAt(const World& world, int team, Vector2 position)
{
    return Unfogged(world, team) || Lookup(world, world.visible[team - 1], position);
}

bool IsExploredAt(const World& world, int team, Vector2 position)
{
    return Unfogged(world, team) || Lookup(world, world.explored[team - 1], position);
}

bool CanSee(const World& world, int team, const Unit& unit)
{
    if (Unfogged(world, team) || unit.team == team) return true;
    if (!IsStructure(unit.kind)) return IsVisibleAt(world, team, XY(unit.position));

    const int size = StatsOf(unit.kind).tiles;
    for (int y = unit.tileY; y < unit.tileY + size; ++y)
        for (int x = unit.tileX; x < unit.tileX + size; ++x)
            if (IsVisibleAt(world, team, world.map.CenterOf(TileCoord{ x, y }))) return true;
    return false;
}

} // namespace rts
