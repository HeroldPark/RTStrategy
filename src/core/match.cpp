// ============================================================================
//  match.cpp - 게임 시작 상태
// ============================================================================
#include "core/match.h"

#include "core/visibility.h"

namespace rts
{

World CreateMatch(const MapData& data)
{
    World world;
    world.map         = data.map;
    world.matchActive = true;

    for (const TileCoord& t : data.mines) SpawnStructure(world, UnitKind::Mine, TEAM_NEUTRAL, t.x, t.y);

    for (int team = TEAM_PLAYER; team <= TEAM_ENEMY; ++team)
    {
        const TileCoord  start = data.starts[team - 1];
        const UnitHandle base  = SpawnStructure(world, UnitKind::Base, team, start.x, start.y);
        world.minerals[team]   = GetRules().startMinerals;

        // 일꾼은 맵 중앙을 향하는 쪽에 세우고, 본진에서 가장 가까운 광산을 캔다
        const Vector3 basePos = Resolve(world, base)->position;
        const float   side    = (basePos.y > 0.0f) ? -1.0f : 1.0f;

        UnitHandle mine;
        float      bestDist = -1.0f;
        for (std::uint32_t i = 0; i < world.units.size(); ++i)
        {
            const Unit& u = world.units[i];
            if (u.kind != UnitKind::Mine) continue;
            const float d = LengthSq(Vec2Sub(XY(u.position), XY(basePos)));
            if (bestDist < 0.0f || d < bestDist) { bestDist = d; mine = HandleOf(world, i); }
        }

        std::vector<UnitHandle> workers;
        for (int k = 0; k < GetRules().startWorkers; ++k)
        {
            const Vector2 at{ basePos.x + (k - (GetRules().startWorkers - 1) * 0.5f) * 28.0f,
                              basePos.y + side * (TILE_SIZE * 2.0f + 10.0f) };
            workers.push_back(SpawnUnit(world, NearestPassable(world.map, at, StatsOf(UnitKind::Worker).radius),
                                        UnitKind::Worker, team));
        }
        if (bestDist >= 0.0f) EnqueueCommand(world, Command::Gather(workers, mine));
    }
    world.fog = true;
    UpdateVisibility(world);
    return world;
}

World CreateSandbox()
{
    World world;
    world.map = MakeTileMap(48, 32);
    // 가운데 벽: 위/아래와 중앙에 통로
    for (int y = 6; y < 26; ++y)
    {
        if (y >= 14 && y < 18) continue;
        world.map.walls[y * world.map.width + 23] = 1;
        world.map.walls[y * world.map.width + 24] = 1;
    }
    for (int k = 0; k < 10; ++k)
    {
        const float y = (k % 5 - 2) * FORMATION_SPACING;
        const float x = 300.0f + (k / 5) * FORMATION_SPACING;
        SpawnUnit(world, Vector2{ -x, y }, UnitKind::Soldier, TEAM_PLAYER);
        SpawnUnit(world, Vector2{ x, y }, UnitKind::Soldier, TEAM_ENEMY);
    }
    return world;
}

} // namespace rts
