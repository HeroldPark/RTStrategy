// ============================================================================
//  ai.cpp - 컴퓨터 플레이어: 채집 -> 생산 -> 병력이 모이면 공격
// ============================================================================
#include "core/ai.h"

#include "core/visibility.h"

#include <algorithm>

namespace rts
{

namespace
{

constexpr std::uint64_t AI_INTERVAL    = 10;     // 0.5초마다 판단
constexpr float         AI_DEFEND_DIST = 420.0f;

std::uint32_t Next(std::uint32_t& state) // xorshift32
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

// 본진 주변에서 지을 자리를 찾는다. 길을 막지 않도록 사방 한 칸을 비운다.
bool FindSite(const World& world, const Unit& base, UnitKind kind, std::uint32_t& rng, Vector3& out)
{
    const int       size   = StatsOf(kind).tiles;
    const TileCoord center = world.map.TileAt(XY(base.position));
    const std::uint32_t offset = Next(rng);

    for (int ring = 3; ring <= 14; ++ring)
    {
        const int side  = ring * 2;
        const int count = side * 4;
        for (int n = 0; n < count; ++n)
        {
            const int k = static_cast<int>((offset + n) % count);
            const int d = k % side;
            int x = 0, y = 0;
            switch (k / side)
            {
            case 0:  x = -ring + d; y = -ring;     break;
            case 1:  x = ring;      y = -ring + d; break;
            case 2:  x = ring - d;  y = ring;      break;
            default: x = -ring;     y = ring - d;  break;
            }
            const int left = center.x + x - size / 2;
            const int top  = center.y + y - size / 2;

            bool free = true;
            for (int ty = top - 1; ty <= top + size && free; ++ty)
                for (int tx = left - 1; tx <= left + size && free; ++tx)
                    free = world.map.Passable(tx, ty);
            if (!free) continue;

            out = world.map.OnGround(Vector2{ world.map.origin.x + (left + size * 0.5f) * TILE_SIZE,
                                              world.map.origin.y + (top + size * 0.5f) * TILE_SIZE });
            return true;
        }
    }
    return false;
}

} // namespace

void UpdateAi(World& world, AiState& ai)
{
    if (world.tick % AI_INTERVAL != 0 || world.winner != 0) return;

    const Unit* base      = nullptr;
    const Unit* enemyBase = nullptr;
    UnitHandle  baseHandle, enemyBaseHandle;
    int         depotsBuilding = 0, barracksCount = 0, workerCount = 0;

    std::vector<UnitHandle> idleWorkers, gatherers, soldiers, idleSoldiers, barracks, sites;
    std::vector<char>       hasBuilder(world.units.size(), 0);

    for (std::uint32_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (!u.alive) continue;
        const UnitHandle h = HandleOf(world, i);

        if (u.team != ai.team)
        {
            if (u.kind == UnitKind::Base && enemyBase == nullptr) { enemyBase = &u; enemyBaseHandle = h; }
            continue;
        }

        if (IsStructure(u.kind) && !u.complete) sites.push_back(h);
        switch (u.kind)
        {
        case UnitKind::Base:
            if (base == nullptr) { base = &u; baseHandle = h; }
            break;
        case UnitKind::Barracks:
            ++barracksCount;
            if (u.complete) barracks.push_back(h);
            break;
        case UnitKind::Depot:
            if (!u.complete) ++depotsBuilding;
            break;
        case UnitKind::Worker:
            ++workerCount;
            if (u.order == UnitOrder::Idle) idleWorkers.push_back(h);
            if (u.order == UnitOrder::Gather) gatherers.push_back(h);
            if (u.order == UnitOrder::Build && Resolve(world, u.targetUnit) != nullptr)
                hasBuilder[u.targetUnit.index] = 1;
            break;
        case UnitKind::Soldier:
            soldiers.push_back(h);
            // 도착해서 Move로 남아 있는 병사도 쉬는 것으로 본다
            if (u.order == UnitOrder::Idle || u.order == UnitOrder::Move) idleSoldiers.push_back(h);
            break;
        case UnitKind::Mine: break;
        }
    }
    if (base == nullptr) return;

    auto issue = [&world, &ai](Command c) {
        c.team = static_cast<std::uint8_t>(ai.team);
        EnqueueCommand(world, std::move(c));
    };

    // --- 광산: 본진에서 가장 가까운 것 ---
    UnitHandle mine;
    float      mineDist = -1.0f;
    for (std::uint32_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (!u.alive || u.kind != UnitKind::Mine) continue;
        const float d = LengthSq(Vec2Sub(XY(u.position), XY(base->position)));
        if (mineDist < 0.0f || d < mineDist) { mineDist = d; mine = HandleOf(world, i); }
    }

    if (!idleWorkers.empty() && mineDist >= 0.0f) issue(Command::Gather(idleWorkers, mine));

    // --- 건설자가 없는 공사장 ---
    std::vector<UnitHandle> builders = gatherers;
    builders.insert(builders.end(), idleWorkers.begin(), idleWorkers.end());
    std::size_t nextBuilder = 0;
    for (UnitHandle site : sites)
    {
        if (!hasBuilder[site.index] && nextBuilder < builders.size())
            issue(Command::Resume({ builders[nextBuilder++] }, site));
    }

    // --- 지출: 보급고 -> 병영 -> 일꾼 -> 병사 ---
    int minerals = world.minerals[ai.team];
    int room     = SupplyCap(world, ai.team) - SupplyUsed(world, ai.team);

    auto build = [&](UnitKind kind) {
        Vector3 where{};
        if (nextBuilder >= builders.size() || !FindSite(world, *base, kind, ai.rng, where)) return;
        issue(Command::Build({ builders[nextBuilder++] }, kind, where));
        minerals -= StatsOf(kind).cost;
    };

    if (room <= 3 && SupplyCap(world, ai.team) < GetRules().maxSupply && depotsBuilding == 0)
    {
        if (minerals >= StatsOf(UnitKind::Depot).cost) build(UnitKind::Depot);
        else minerals = 0; // 보급고 값을 모을 때까지 다른 지출을 미룬다
    }

    const int wantedBarracks = workerCount < 7 ? 0
                             : std::min(GetRules().aiBarracks, 1 + std::max(0, minerals - 100) / 150 + (barracksCount > 1));
    if (barracksCount < wantedBarracks && minerals >= StatsOf(UnitKind::Barracks).cost)
        build(UnitKind::Barracks);

    if (workerCount < GetRules().aiWorkers && base->queue.empty() && minerals >= StatsOf(UnitKind::Worker).cost &&
        room >= StatsOf(UnitKind::Worker).supplyUsed)
    {
        issue(Command::Train(baseHandle, UnitKind::Worker));
        minerals -= StatsOf(UnitKind::Worker).cost;
        room     -= StatsOf(UnitKind::Worker).supplyUsed;
    }

    for (UnitHandle b : barracks)
    {
        if (!Resolve(world, b)->queue.empty() || minerals < StatsOf(UnitKind::Soldier).cost ||
            room < StatsOf(UnitKind::Soldier).supplyUsed)
            continue;
        issue(Command::Train(b, UnitKind::Soldier));
        minerals -= StatsOf(UnitKind::Soldier).cost;
        room     -= StatsOf(UnitKind::Soldier).supplyUsed;
    }

    if (enemyBase == nullptr) return;

    // --- 방어: 본진 근처에 적 유닛이 오면 쉬는 병사를 보낸다 ---
    for (const Unit& u : world.units)
    {
        if (!u.alive || IsStructure(u.kind) || u.team == ai.team || u.team == TEAM_NEUTRAL) continue;
        if (!CanSee(world, ai.team, u)) continue;
        if (LengthSq(Vec2Sub(XY(u.position), XY(base->position))) > AI_DEFEND_DIST * AI_DEFEND_DIST) continue;
        if (!idleSoldiers.empty()) issue(Command::AttackMove(idleSoldiers, u.position));
        return;
    }

    // --- 공격 ---
    // 광물을 더 구할 수 없으면 남은 병력을 모두 보낸다 (교착 방지)
    const bool starved = mineDist < 0.0f && world.minerals[ai.team] < StatsOf(UnitKind::Soldier).cost;
    if (starved)
    {
        std::vector<UnitHandle> everyone = idleSoldiers;
        everyone.insert(everyone.end(), idleWorkers.begin(), idleWorkers.end());
        if (everyone.empty()) return;
        // 일꾼은 자동 공격이 없으므로 본진이 보이면 직접 공격시킨다
        if (CanSee(world, ai.team, *enemyBase)) issue(Command::Attack(everyone, enemyBaseHandle));
        else issue(Command::AttackMove(everyone, enemyBase->position));
    }
    else if (world.tick >= static_cast<std::uint64_t>(GetRules().aiFirstWaveSec) * 20 && static_cast<int>(idleSoldiers.size()) >= ai.waveSize)
    {
        issue(Command::AttackMove(idleSoldiers, enemyBase->position));
        ai.waveSize = std::min(30, ai.waveSize + 3 + static_cast<int>(Next(ai.rng) % 3));
    }
}

} // namespace rts
