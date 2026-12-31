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
    int         depotsBuilding = 0, barracksCount = 0, airfieldCount = 0, carrierCount = 0, workerCount = 0;
    int         soldierCount = 0, marineCount = 0;

    // 병사·전투기·모함을 함께 "병력(army)"으로 다룬다: 방어도 공격도 같이 나간다.
    // (드론은 모함에 매여 움직이므로 명령 대상이 아니다)
    std::vector<UnitHandle> idleWorkers, gatherers, idleArmy, barracks, airfields, carriers, sites;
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
        case UnitKind::Airfield:
            ++airfieldCount;
            if (u.complete) airfields.push_back(h);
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
        case UnitKind::Carrier:
            ++carrierCount;
            carriers.push_back(h);
            if (u.order == UnitOrder::Idle || u.order == UnitOrder::Move) idleArmy.push_back(h);
            break;
        case UnitKind::Soldier:
        case UnitKind::Marine:
        case UnitKind::Fighter:
            if (u.kind == UnitKind::Soldier) ++soldierCount;
            if (u.kind == UnitKind::Marine) ++marineCount;
            // 도착해서 Move로 남아 있는 병력도 쉬는 것으로 본다
            if (u.order == UnitOrder::Idle || u.order == UnitOrder::Move) idleArmy.push_back(h);
            break;
        case UnitKind::Drone: break; // 모함이 알아서 내보내고 거둔다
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

    // 공항은 지금 짓고 싶은 만큼 병영을 세운 뒤에 (최소 하나는 있어야 한다).
    // 지상 병력 없이 공군부터 가면 초반에 그냥 밀린다.
    if (barracksCount >= wantedBarracks && barracksCount > 0 && airfieldCount < GetRules().aiAirfields &&
        minerals >= StatsOf(UnitKind::Airfield).cost)
        build(UnitKind::Airfield);

    if (workerCount < GetRules().aiWorkers && base->queue.empty() && minerals >= StatsOf(UnitKind::Worker).cost &&
        room >= StatsOf(UnitKind::Worker).supplyUsed)
    {
        issue(Command::Train(baseHandle, UnitKind::Worker));
        minerals -= StatsOf(UnitKind::Worker).cost;
        room     -= StatsOf(UnitKind::Worker).supplyUsed;
    }

    auto trainFrom = [&](const std::vector<UnitHandle>& from, UnitKind kind) {
        for (UnitHandle b : from)
        {
            if (!Resolve(world, b)->queue.empty() || minerals < StatsOf(kind).cost ||
                room < StatsOf(kind).supplyUsed)
                continue;
            issue(Command::Train(b, kind));
            minerals -= StatsOf(kind).cost;
            room     -= StatsOf(kind).supplyUsed;
        }
    };
    // 모함은 비싸서 그냥 두면 전투기·병사가 광물을 먼저 다 써 버린다. 보급고와 같은 방식으로
    // 값을 모으는 동안 다른 생산을 멈춘다. 단 인구 여유가 없으면 아예 포기하고 평소대로 간다
    // (여기서 붙잡고 있으면 인구가 찬 채로 아무것도 못 뽑는 교착이 생긴다).
    const KindStats& carrierStats = StatsOf(UnitKind::Carrier);
    if (carrierCount < GetRules().aiCarriers && !airfields.empty() && room >= carrierStats.supplyUsed &&
        Resolve(world, airfields.front())->queue.empty())
    {
        if (minerals >= carrierStats.cost)
        {
            issue(Command::Train(airfields.front(), UnitKind::Carrier));
            minerals -= carrierStats.cost;
            room     -= carrierStats.supplyUsed;
        }
        else
        {
            minerals = 0; // 모으는 중
        }
    }

    trainFrom(airfields, UnitKind::Fighter);

    // 병영은 병사와 해병을 섞어 뽑는다. 병사는 공중을 못 치므로 해병이 없으면
    // 적 전투기·모함 앞에서 아무것도 할 수 없다. 대략 병사 둘에 해병 하나.
    for (UnitHandle b : barracks)
    {
        const UnitKind kind = (marineCount * 2 < soldierCount) ? UnitKind::Marine : UnitKind::Soldier;
        if (!Resolve(world, b)->queue.empty() || minerals < StatsOf(kind).cost ||
            room < StatsOf(kind).supplyUsed)
            continue;
        issue(Command::Train(b, kind));
        minerals -= StatsOf(kind).cost;
        room     -= StatsOf(kind).supplyUsed;
        if (kind == UnitKind::Marine) ++marineCount;
        else ++soldierCount;
    }

    // 모함의 빈 격납고를 채운다 (TrainError가 한도를 막아 준다)
    for (UnitHandle c : carriers)
    {
        if (TrainError(world, c, UnitKind::Drone) != nullptr) continue;
        issue(Command::Train(c, UnitKind::Drone));
        minerals -= StatsOf(UnitKind::Drone).cost;
    }

    if (enemyBase == nullptr) return;

    // --- 방어: 본진 근처에 적 유닛이 오면 쉬는 병사를 보낸다 ---
    for (const Unit& u : world.units)
    {
        if (!u.alive || IsStructure(u.kind) || u.team == ai.team || u.team == TEAM_NEUTRAL) continue;
        if (!CanSee(world, ai.team, u)) continue;
        if (LengthSq(Vec2Sub(XY(u.position), XY(base->position))) > AI_DEFEND_DIST * AI_DEFEND_DIST) continue;
        if (!idleArmy.empty()) issue(Command::AttackMove(idleArmy, u.position));
        return;
    }

    // --- 공격 ---
    // 광물을 더 구할 수 없으면 남은 병력을 모두 보낸다 (교착 방지)
    const bool starved = mineDist < 0.0f && world.minerals[ai.team] < StatsOf(UnitKind::Soldier).cost;
    if (starved)
    {
        std::vector<UnitHandle> everyone = idleArmy;
        everyone.insert(everyone.end(), idleWorkers.begin(), idleWorkers.end());
        if (everyone.empty()) return;
        // 일꾼은 자동 공격이 없으므로 본진이 보이면 직접 공격시킨다
        if (CanSee(world, ai.team, *enemyBase)) issue(Command::Attack(everyone, enemyBaseHandle));
        else issue(Command::AttackMove(everyone, enemyBase->position));
    }
    else if (world.tick >= static_cast<std::uint64_t>(GetRules().aiFirstWaveSec) * 20 && static_cast<int>(idleArmy.size()) >= ai.waveSize)
    {
        issue(Command::AttackMove(idleArmy, enemyBase->position));
        ai.waveSize = std::min(30, ai.waveSize + 3 + static_cast<int>(Next(ai.rng) % 3));
    }
}

} // namespace rts
