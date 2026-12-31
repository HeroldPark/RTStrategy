// ============================================================================
//  simulation.cpp - 고정 틱(20Hz) 게임 시뮬레이션
// ============================================================================
#include "core/simulation.h"

#include "core/pathfinding.h"
#include "core/visibility.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace rts
{

namespace
{

constexpr float TARGET_CELL = AGGRO_RANGE + TILE_SIZE * 2.0f; // 적 탐색 격자 (건물 반폭 여유)

float Distance(Vector2 a, Vector2 b) { return std::sqrt(LengthSq(Vec2Sub(a, b))); }

// 높이를 뺀 지상 평면 거리. 도착·경유지·대형 판정은 전부 이것을 쓴다 —
// 경사면에 서 있다고 해서 목표에서 "멀어진" 것으로 취급하면 안 되기 때문이다.
// 사거리 판정도 같은 이유로 평면 거리를 쓴다(unit.h의 GroundDistanceToBody).
// 높이를 포함하는 DistanceToBody는 "건물에 붙었는가"처럼 실제로 닿아야 하는 판정에만 쓴다.
float FlatDist(Vector3 a, Vector3 b) { return std::sqrt(GroundDistSq(a, b)); }

// 지상 좌표를 현재 지형 높이에 올린 월드 좌표
Vector3 Grounded(const World& world, Vector2 ground) { return world.map.OnGround(ground); }

// 나는 유닛은 벽에 막히지 않으므로 맵 밖으로 나가는 것을 여기서만 막는다.
// (지상 유닛은 PushOutOfWalls가 경계 밖 타일을 통행 불가로 보아 막아 준다)
Vector2 InsideMap(const TileMap& map, Vector2 ground, float radius)
{
    if (!map.Enabled()) return ground;
    const Vector2 lo = map.Min(), hi = map.Max();
    return Vector2{ ClampF(ground.x, lo.x + radius, hi.x - radius),
                    ClampF(ground.y, lo.y + radius, hi.y - radius) };
}

// 그 유닛이 (x, y)에 있을 때의 위치. 나는 유닛은 지형 위 FLIGHT_HEIGHT 높이에 뜨고 맵 안에 갇힌다.
Vector3 Placed(const World& world, const Unit& u, Vector2 ground)
{
    if (!IsFlying(u.kind)) return world.map.OnGround(ground);
    const Vector2 inside = InsideMap(world.map, ground, u.radius);
    return XYZ(inside, world.map.OnGround(inside).z + FLIGHT_HEIGHT);
}

bool IsMobile(const Unit& u) { return u.alive && !IsStructure(u.kind); }

float Reach(const Unit& u) { return u.radius + StatsOf(u.kind).range; }

// 사거리는 지상 평면에서만 잰다 (GroundDistanceToBody 주석 참고).
// 이 덕분에 지상 유닛이 머리 위 전투기를 쏠 수 있고, 전투기도 지상을 때릴 수 있다.
bool InAttackRange(const Unit& attacker, const Unit& victim)
{
    return GroundDistanceToBody(victim, attacker.position) <= Reach(attacker);
}

bool Touching(const Unit& u, const Unit& structure)
{
    return DistanceToBody(structure, u.position) <= u.radius + INTERACT_MARGIN;
}

// 건물에 붙기 위해 서야 하는 지점 (유닛 쪽 변의 바로 바깥)
Vector2 ApproachPoint(const World& world, const Unit& u, const Unit& structure)
{
    const Rectangle r    = FootprintOf(structure);
    const float     pad  = u.radius + 2.0f;
    const Vector2   edge = { ClampF(u.position.x, r.x - pad, r.x + r.width + pad),
                             ClampF(u.position.y, r.y - pad, r.y + r.height + pad) };
    return NearestPassable(world.map, edge, u.radius);
}

// count개를 center 중심의 격자에 놓을 때 k번째 칸 위치 (화면 좌표처럼 +y가 아래)
Vector2 GridSlot(Vector2 center, int k, int count)
{
    const int columns = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count))));
    const int rows    = (count + columns - 1) / columns;
    const int col     = k % columns;
    const int row     = k / columns;

    return Vector2{ center.x + (static_cast<float>(col) - (columns - 1) * 0.5f) * FORMATION_SPACING,
                    center.y + (static_cast<float>(row) - (rows - 1) * 0.5f) * FORMATION_SPACING };
}

void ResetNav(Unit& u)
{
    u.path.clear();
    u.needsPath  = false;
    u.stuckTicks = 0;
    u.navGoal    = u.position;
}

// 새 명령을 내리기 전에 이전 명령의 흔적을 지운다
void SetOrder(Unit& u, UnitOrder order)
{
    u.order      = order;
    u.target     = u.position;
    u.targetUnit = UnitHandle{};
    u.engage     = UnitHandle{};
    u.waypoints.clear();
    u.workTicks = 0;
    ResetNav(u);
}

// ---------------------------------------------------------------------------
// 명령 적용
// ---------------------------------------------------------------------------
std::vector<Unit*> Targets(World& world, const Command& command)
{
    std::vector<Unit*> result;
    result.reserve(command.units.size());
    for (UnitHandle handle : command.units)
    {
        Unit* u = Resolve(world, handle);
        if (u != nullptr && (command.team == TEAM_NEUTRAL || u->team == command.team)) result.push_back(u);
    }
    return result;
}

// 그룹 이동은 대표 한 명의 경로를 계산해 함께 쓴다. 경로에 합류할 수 없는 유닛만
// 개별 경로를 요청한다(틱당 MAX_PATHS_PER_TICK개).
void ShareLeaderPath(World& world, const std::vector<Unit*>& movers, Vector2 goal)
{
    if (!world.map.Enabled() || movers.empty()) return;

    Vector2 center{ 0.0f, 0.0f };
    for (const Unit* u : movers) { center.x += u->position.x; center.y += u->position.y; }
    center.x /= movers.size();
    center.y /= movers.size();

    const Unit* leader = movers.front();
    for (const Unit* u : movers)
    {
        if (Distance(XY(u->position), center) < Distance(XY(leader->position), center)) leader = u;
    }

    // A*는 지상 평면에서 돈다. 나온 경유지는 아래에서 지형 높이에 드리운다.
    const PathResult route = FindPath(world.map, XY(leader->position), goal, leader->radius);

    for (Unit* u : movers)
    {
        if (LineClear(world.map, XY(u->position), XY(u->target), u->radius * 0.9f)) continue;

        // 경로에서 내가 바로 갈 수 있는 가장 먼 지점부터 따라간다
        for (std::size_t i = route.points.size(); i-- > 0;)
        {
            if (!LineClear(world.map, XY(u->position), route.points[i], u->radius * 0.9f)) continue;
            if (!LineClear(world.map, route.points.back(), XY(u->target), u->radius * 0.9f)) break;
            u->path.clear();
            for (std::size_t n = i; n < route.points.size(); ++n)
                u->path.push_back(Grounded(world, route.points[n]));
            u->navGoal = u->target;
            break;
        }
    }
}

void ApplyMove(World& world, const Command& command, UnitOrder order)
{
    std::vector<Unit*> movers;
    for (Unit* u : Targets(world, command))
    {
        if (!IsStructure(u->kind)) movers.push_back(u);
    }

    std::vector<Unit*> starting;
    const int          count = static_cast<int>(movers.size());
    for (int k = 0; k < count; ++k)
    {
        Unit& u = *movers[k];
        // 나는 유닛은 통행 가능한 칸으로 당기지 않는다 (벽 위에 떠 있어도 된다)
        const Vector2 raw  = GridSlot(XY(command.position), k, count);
        const Vector2 slot = IsFlying(u.kind) ? raw : NearestPassable(world.map, raw, u.radius);

        if (command.queued && (u.order == UnitOrder::Move || u.order == UnitOrder::AttackMove))
        {
            u.waypoints.push_back(Placed(world, u, slot));
        }
        else
        {
            SetOrder(u, order);
            u.target = Placed(world, u, slot);
            if (!IsFlying(u.kind)) starting.push_back(&u); // 경로탐색은 지상 유닛만
        }
    }
    ShareLeaderPath(world, starting, NearestPassable(world.map, XY(command.position), UNIT_RADIUS));
}

// 지금 위치 <-> command.position을 왕복하는 순찰을 건다 (대형은 Move와 같은 격자 슬롯)
void ApplyPatrol(World& world, const Command& command)
{
    std::vector<Unit*> movers;
    for (Unit* u : Targets(world, command))
    {
        if (!IsStructure(u->kind)) movers.push_back(u);
    }

    std::vector<Unit*> starting;
    const int          count = static_cast<int>(movers.size());
    for (int k = 0; k < count; ++k)
    {
        Unit&         u   = *movers[k];
        const Vector2 raw = GridSlot(XY(command.position), k, count);
        const Vector2 to  = IsFlying(u.kind) ? raw : NearestPassable(world.map, raw, u.radius);

        const Vector3 from = u.position;
        SetOrder(u, UnitOrder::Patrol);
        u.patrolA       = from;
        u.patrolB       = Placed(world, u, to);
        u.patrolForward = true;
        u.target        = u.patrolB;
        if (!IsFlying(u.kind)) starting.push_back(&u);
    }
    ShareLeaderPath(world, starting, NearestPassable(world.map, XY(command.position), UNIT_RADIUS));
}

// 건물 자리에 서 있던 유닛을 밖으로 옮긴다
void EjectUnits(World& world)
{
    for (Unit& u : world.units)
    {
        if (!IsMobile(u) || IsFlying(u.kind)) continue; // 나는 유닛은 건물 위를 지난다
        if (CircleClear(world.map, XY(u.position), u.radius * 0.5f)) continue;
        u.position         = Grounded(world, NearestPassable(world.map, XY(u.position), u.radius));
        u.previousPosition = u.position;
    }
}

void ApplyBuild(World& world, const Command& command)
{
    std::vector<Unit*> workers;
    for (Unit* u : Targets(world, command))
    {
        if (u->kind == UnitKind::Worker) workers.push_back(u);
    }
    if (workers.empty()) return;

    const int  team = workers.front()->team;
    UnitHandle site = command.target;
    const Unit* existing = Resolve(world, site);

    if (existing == nullptr)
    {
        if (BuildError(world, team, command.kind, XY(command.position)) != nullptr) return;

        // 유닛 생성으로 배열이 재할당될 수 있으므로 포인터를 다시 모은다
        const TileCoord t = FootprintTile(world.map, command.kind, XY(command.position));
        world.minerals[team] -= StatsOf(command.kind).cost;
        site = SpawnStructure(world, command.kind, team, t.x, t.y, false);
        EjectUnits(world);
        workers.clear();
        for (Unit* u : Targets(world, command))
        {
            if (u->kind == UnitKind::Worker && u->team == team) workers.push_back(u);
        }
    }
    else if (existing->complete || existing->team != team)
    {
        return;
    }

    for (Unit* u : workers)
    {
        SetOrder(*u, UnitOrder::Build);
        u->targetUnit = site;
    }
}

void ApplyCommand(World& world, const Command& command)
{
    switch (command.type)
    {
    case CommandType::Move:       ApplyMove(world, command, UnitOrder::Move); break;
    case CommandType::AttackMove: ApplyMove(world, command, UnitOrder::AttackMove); break;
    case CommandType::Attack:
    {
        const Unit* victim = Resolve(world, command.target);
        if (victim == nullptr) break;
        for (Unit* u : Targets(world, command))
        {
            if (IsStructure(u->kind) || !IsHostile(*u, *victim)) continue;
            if (command.team != TEAM_NEUTRAL && !CanSee(world, command.team, *victim)) continue;
            SetOrder(*u, UnitOrder::Attack);
            u->targetUnit = command.target;
        }
        break;
    }
    case CommandType::Stop:
    case CommandType::Hold:
        for (Unit* u : Targets(world, command))
        {
            if (!IsStructure(u->kind))
                SetOrder(*u, command.type == CommandType::Stop ? UnitOrder::Idle : UnitOrder::Hold);
        }
        break;
    case CommandType::Gather:
    {
        const Unit* mine = Resolve(world, command.target);
        if (mine == nullptr || mine->kind != UnitKind::Mine) break;
        for (Unit* u : Targets(world, command))
        {
            if (u->kind != UnitKind::Worker) continue;
            SetOrder(*u, UnitOrder::Gather);
            u->targetUnit = command.target;
        }
        break;
    }
    case CommandType::Build: ApplyBuild(world, command); break;
    case CommandType::Train:
        if (!command.units.empty())
        {
            Unit* b = Resolve(world, command.units[0]);
            if (b == nullptr || (command.team != TEAM_NEUTRAL && b->team != command.team)) break;
            if (TrainError(world, command.units[0], command.kind) != nullptr) break;
            world.minerals[b->team] -= StatsOf(command.kind).cost;
            b->queue.push_back(command.kind);
        }
        break;
    case CommandType::Rally:
        for (Unit* u : Targets(world, command))
        {
            if (!IsStructure(u->kind)) continue;
            u->rally    = command.position;
            u->hasRally = true;
        }
        break;
    case CommandType::Spawn:
        for (int k = 0; k < command.count; ++k)
        {
            const float radius = StatsOf(command.kind).radius;
            SpawnUnit(world, NearestPassable(world.map, GridSlot(XY(command.position), k, command.count), radius),
                      command.kind, command.team == TEAM_NEUTRAL ? TEAM_PLAYER : command.team);
        }
        break;
    case CommandType::Remove:
        for (UnitHandle handle : command.units)
        {
            const Unit* u = Resolve(world, handle);
            if (u != nullptr && (command.team == TEAM_NEUTRAL || u->team == command.team)) RemoveUnit(world, handle);
        }
        break;
    case CommandType::Patrol: ApplyPatrol(world, command); break;
    }
}

// 이번 틱까지 발행된 명령을 넣은 순서대로 적용하고, 미래 틱의 명령은 남겨 둔다.
void ApplyDueCommands(World& world)
{
    std::vector<Command> due;
    std::vector<Command> later;
    for (Command& command : world.pending)
    {
        (command.tick <= world.tick ? due : later).push_back(std::move(command));
    }
    world.pending = std::move(later);
    for (Command& command : due)
    {
        ApplyCommand(world, command);
        command.tick = world.tick;
        world.history.push_back(std::move(command));
    }
}

// ---------------------------------------------------------------------------
// 적 탐색
// ---------------------------------------------------------------------------
// range(몸체 가장자리 기준) 안의 가장 가까운 적. 유닛을 건물보다 먼저 고른다.
UnitHandle FindEnemy(const World& world, const Unit& u, float range, std::vector<int>& scratch)
{
    world.targetGrid.Around(XY(u.position), scratch);

    int   best      = -1;
    float bestDist  = 0.0f;
    bool  bestMobile = false;
    for (int j : scratch)
    {
        const Unit& other = world.units[j];
        if (!other.alive || !IsHostile(u, other) || !CanSee(world, u.team, other)) continue;
        if (!CanAttack(u, other)) continue; // 병사는 머리 위 전투기를 고르지 않는다

        const float d = GroundDistanceToBody(other, u.position);
        if (d > range) continue;

        const bool mobile = !IsStructure(other.kind);
        if (best < 0 || (mobile && !bestMobile) || (mobile == bestMobile && d < bestDist))
        {
            best       = j;
            bestDist   = d;
            bestMobile = mobile;
        }
    }
    return best < 0 ? UnitHandle{} : HandleOf(world, static_cast<std::uint32_t>(best));
}

const Unit* NearestOf(const World& world, Vector2 from, UnitKind kind, int team, UnitHandle* handle = nullptr)
{
    const Unit* best     = nullptr;
    float       bestDist = 0.0f;
    for (std::uint32_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (!u.alive || u.kind != kind || u.team != team || !u.complete) continue;
        if (kind == UnitKind::Mine && u.resources <= 0) continue;

        const float d = LengthSq(Vec2Sub(XY(u.position), from));
        if (best == nullptr || d < bestDist)
        {
            best     = &u;
            bestDist = d;
            if (handle != nullptr) *handle = HandleOf(world, i);
        }
    }
    return best;
}

// ---------------------------------------------------------------------------
// 행동 결정: 이번 틱에 가야 할 곳 (없으면 false)
// ---------------------------------------------------------------------------
// 교전 상대를 갱신하고, 쫓아가야 하면 goal을 채운다
bool Engage(const World& world, Unit& u, std::uint32_t index, float range, bool chase, Vector2& goal,
            std::vector<int>& scratch)
{
    const Unit* enemy = Resolve(world, u.engage);
    if (enemy != nullptr && (!CanAttack(u, *enemy) ||
                             GroundDistanceToBody(*enemy, u.position) > (chase ? range * 1.5f : range)))
    {
        enemy    = nullptr;
        u.engage = UnitHandle{};
    }
    // 건물을 치는 중이면 유닛이 나타났는지 계속 살핀다
    if ((enemy == nullptr || IsStructure(enemy->kind)) && (world.tick + index) % ACQUIRE_INTERVAL == 0)
    {
        u.engage = FindEnemy(world, u, range, scratch);
        enemy    = Resolve(world, u.engage);
    }
    if (enemy == nullptr) return false;

    // 나는 유닛은 건물 옆에 "붙을" 필요가 없다 (ApproachPoint는 통행 가능한 칸으로 당긴다)
    const bool approach = IsStructure(enemy->kind) && !IsFlying(u.kind);
    goal = InAttackRange(u, *enemy) ? XY(u.position)
         : (approach ? ApproachPoint(world, u, *enemy) : XY(enemy->position));
    return true;
}

bool DecideGather(World& world, Unit& u, Vector2& goal)
{
    const Unit* mine = Resolve(world, u.targetUnit);
    if (mine == nullptr || mine->resources <= 0)
    {
        mine = NearestOf(world, XY(u.position), UnitKind::Mine, TEAM_NEUTRAL, &u.targetUnit);
    }

    if (u.carrying >= GetRules().carryAmount || (mine == nullptr && u.carrying > 0))
    {
        const Unit* base = NearestOf(world, XY(u.position), UnitKind::Base, u.team);
        if (base == nullptr) return false;
        if (Touching(u, *base))
        {
            world.minerals[u.team] += u.carrying;
            u.carrying = 0;
            return false;
        }
        goal = ApproachPoint(world, u, *base);
        return true;
    }

    if (mine == nullptr)
    {
        SetOrder(u, UnitOrder::Idle);
        return false;
    }
    if (!Touching(u, *mine))
    {
        u.workTicks = 0;
        goal        = ApproachPoint(world, u, *mine);
        return true;
    }
    if (++u.workTicks >= GetRules().gatherTicks)
    {
        Unit* source = Resolve(world, u.targetUnit);
        const int amount = std::min(GetRules().carryAmount, source->resources);
        source->resources -= amount;
        u.carrying        = amount;
        u.workTicks       = 0;
    }
    return false;
}

bool Decide(World& world, std::uint32_t index, Vector2& goal, std::vector<int>& scratch)
{
    Unit&      u      = world.units[index];
    // 모함은 스스로 쏘지 않지만 적을 "찾아야" 드론을 내보낼 수 있다
    const bool combat = IsArmed(u.kind) || u.kind == UnitKind::Carrier;

    // 드론은 플레이어의 명령을 받지 않는다. 모함에서 DRONE_LEASH 안에 머무르며 적을 요격하고,
    // 적이 없으면 모함으로 돌아간다 (UpdateCarriers가 가까워진 드론을 다시 싣는다).
    if (u.kind == UnitKind::Drone)
    {
        const Unit* mother = Resolve(world, u.carrier);
        if (mother == nullptr) return false; // 모함을 잃었다: UpdateCarriers가 곧 치운다
        const Vector2 home   = XY(mother->position);
        const bool    onLeash = Distance(XY(u.position), home) <= DRONE_LEASH;
        if (onLeash && Engage(world, u, index, AGGRO_RANGE, true, goal, scratch)) return true;
        u.engage = UnitHandle{};
        goal     = home;
        return true;
    }

    switch (u.order)
    {
    case UnitOrder::Idle:
        return combat && Engage(world, u, index, AGGRO_RANGE, true, goal, scratch);

    case UnitOrder::Hold:
        if (combat) Engage(world, u, index, Reach(u), false, goal, scratch);
        return false;

    case UnitOrder::Move:
    case UnitOrder::AttackMove:
        if (u.order == UnitOrder::AttackMove && combat &&
            Engage(world, u, index, AGGRO_RANGE, true, goal, scratch))
        {
            return true;
        }
        // 중간 지점에 충분히 가까우면 다음 지점으로 넘어간다.
        while (!u.waypoints.empty() && FlatDist(u.position, u.target) <= WAYPOINT_RADIUS)
        {
            u.target = u.waypoints.front();
            u.waypoints.erase(u.waypoints.begin());
        }
        // Move는 도착해도 명령을 남긴다 (밀려나면 슬롯으로 복귀). AttackMove는 끝나면 대기.
        if (u.order == UnitOrder::AttackMove && u.waypoints.empty() &&
            FlatDist(u.position, u.target) <= WAYPOINT_RADIUS)
        {
            u.order = UnitOrder::Idle;
            return false;
        }
        goal = XY(u.target);
        return true;

    case UnitOrder::Attack:
    {
        const Unit* victim = Resolve(world, u.targetUnit);
        if (victim == nullptr || !CanAttack(u, *victim))
        {
            // 대상 사망 또는 칠 수 없는 상대(공중): 대기로 돌려 자동 탐색에 맡긴다
            SetOrder(u, UnitOrder::Idle);
            return false;
        }
        // 안개 속으로 사라지면 마지막으로 쫓던 곳까지만 간다
        if (!CanSee(world, u.team, *victim))
        {
            const Vector3 last = u.navGoal;
            SetOrder(u, UnitOrder::AttackMove);
            u.target = last;
            return false;
        }
        u.engage = u.targetUnit;
        if (InAttackRange(u, *victim)) return false;
        goal = (IsStructure(victim->kind) && !IsFlying(u.kind)) ? ApproachPoint(world, u, *victim)
                                                                  : XY(victim->position);
        return true;
    }

    case UnitOrder::Patrol:
        if (combat && Engage(world, u, index, AGGRO_RANGE, true, goal, scratch)) return true;
        if (FlatDist(u.position, u.target) <= WAYPOINT_RADIUS)
        {
            u.patrolForward = !u.patrolForward;
            u.target        = u.patrolForward ? u.patrolB : u.patrolA;
        }
        goal = XY(u.target);
        return true;

    case UnitOrder::Gather: return DecideGather(world, u, goal);

    case UnitOrder::Build:
    {
        const Unit* site = Resolve(world, u.targetUnit);
        if (site == nullptr || site->complete)
        {
            // 공사가 끝나면 가까운 광산이 있을 때는 다시 캐러 간다
            SetOrder(u, UnitOrder::Idle);
            UnitHandle  mine;
            const Unit* nearest = NearestOf(world, XY(u.position), UnitKind::Mine, TEAM_NEUTRAL, &mine);
            if (nearest != nullptr && FlatDist(u.position, nearest->position) <= AUTO_GATHER_RANGE)
            {
                u.order      = UnitOrder::Gather;
                u.targetUnit = mine;
            }
            return false;
        }
        if (Touching(u, *site)) return false;
        goal = ApproachPoint(world, u, *site);
        return true;
    }
    }
    return false;
}

// goal까지 직선으로 갈 수 있으면 바로, 아니면 경로를 요청한다
void Navigate(const World& world, Unit& u, Vector2 goal)
{
    // 나는 유닛은 지형을 무시하므로 언제나 목표를 향해 똑바로 간다 (경로탐색 없음)
    if (IsFlying(u.kind) || LineClear(world.map, XY(u.position), goal, u.radius * 0.9f))
    {
        u.path.clear();
        u.needsPath = false;
        u.navGoal   = Placed(world, u, goal);
    }
    else if (Distance(goal, XY(u.navGoal)) > TILE_SIZE || (u.path.empty() && !u.needsPath))
    {
        u.path.clear();
        u.needsPath = true;
        u.navGoal   = Placed(world, u, goal);
    }
}

void ProcessPathRequests(World& world)
{
    const std::uint32_t count  = static_cast<std::uint32_t>(world.units.size());
    int                 budget = MAX_PATHS_PER_TICK;
    for (std::uint32_t n = 0; n < count && budget > 0; ++n)
    {
        const std::uint32_t i = (world.pathCursor + n) % count;
        Unit& u = world.units[i];
        if (!u.alive || !u.needsPath) continue;

        PathResult route = FindPath(world.map, XY(u.position), XY(u.navGoal), u.radius);
        u.needsPath = false;
        u.path.clear();
        for (const Vector2& p : route.points) u.path.push_back(Grounded(world, p)); // 경유지를 지형에 드리운다
        // 갈 수 없는 목적지: 갈 수 있는 가장 가까운 곳을 목적지로 삼는다
        if (!route.reached && !u.path.empty() &&
            (u.order == UnitOrder::Move || u.order == UnitOrder::AttackMove || u.order == UnitOrder::Patrol))
        {
            u.target  = u.path.back();
            u.navGoal = u.target;
        }
        --budget;
        world.pathCursor = i + 1;
    }
}

// ---------------------------------------------------------------------------
// 이동
// ---------------------------------------------------------------------------
void MoveUnits(World& world, const std::vector<char>& wants, float dt)
{
    std::vector<Unit>& units = world.units;
    const int          count = static_cast<int>(units.size());

    std::vector<Vector2> velocity(units.size(), Vector2{ 0.0f, 0.0f });
    float                maxRadius = 0.0f;

    // 1) 목표 방향 속도
    for (int i = 0; i < count; ++i)
    {
        Unit& u = units[i];
        if (!IsMobile(u)) continue;

        u.previousPosition = u.position; // 렌더 보간용: 직전 틱 위치 저장
        maxRadius          = std::max(maxRadius, u.radius);
        if (!wants[i] || (u.path.empty() && u.needsPath)) continue;

        // 지나간 중간 지점은 버린다 (판정은 전부 지상 평면에서)
        while (u.path.size() > 1 &&
               (FlatDist(u.position, u.path[0]) <= u.radius ||
                (FlatDist(u.position, u.path[0]) <= u.radius * 3.0f &&
                 LineClear(world.map, XY(u.position), XY(u.path[1]), u.radius * 0.9f))))
        {
            u.path.erase(u.path.begin());
        }
        if (u.path.size() == 1 && FlatDist(u.position, u.path[0]) <= ARRIVE_RADIUS) u.path.clear();

        const Vector2 next     = u.path.empty() ? XY(u.navGoal) : XY(u.path.front());
        const Vector2 toTarget = Vec2Sub(next, XY(u.position));
        const float   dist     = std::sqrt(LengthSq(toTarget));
        if (dist <= ARRIVE_RADIUS) continue;

        // 남은 거리가 한 틱 이동량보다 짧으면 남은 거리만큼만 가서 정확히 목표에 닿는다.
        float speed = StatsOf(u.kind).speed;
        if (dist < speed * dt) speed = dist / dt;

        velocity[i].x += (toTarget.x / dist) * speed;
        velocity[i].y += (toTarget.y / dist) * speed;
    }

    // 2) Separation steering (채집 중인 일꾼은 서로 통과한다)
    world.grid.Build(units, maxRadius * 2.0f + SEPARATION_MARGIN);

    std::vector<int> neighbors;
    for (int i = 0; i < count; ++i)
    {
        if (!IsMobile(units[i]) || units[i].order == UnitOrder::Gather) continue;

        world.grid.Query(i, neighbors);
        for (int j : neighbors)
        {
            const Unit& a = units[i];
            const Unit& b = units[j];
            if (!IsMobile(b) || b.order == UnitOrder::Gather) continue;
            // 하늘과 땅은 서로 밀지 않는다 (같은 층끼리만 자리를 다툰다)
            if (IsFlying(a.kind) != IsFlying(b.kind)) continue;

            const Vector2 diff    = Vec2Sub(XY(a.position), XY(b.position)); // b -> a 방향
            const float   distSq  = LengthSq(diff);
            const float   minDist = a.radius + b.radius + SEPARATION_MARGIN;

            if (distSq >= minDist * minDist) continue;

            const float dist = std::sqrt(distSq);

            Vector2 dir;
            if (dist > 0.0001f)
            {
                dir = Vector2{ diff.x / dist, diff.y / dist };
            }
            else
            {
                // 정확히 같은 좌표일 때(0으로 나누기 방지) 황금각으로 임의의 방향을 만든다.
                const float angle = static_cast<float>(i) * 2.39996323f;
                dir = Vector2{ std::cos(angle), std::sin(angle) };
            }

            const float overlapRatio = (minDist - dist) / minDist; // 0(안 겹침) ~ 1(완전 겹침)
            const float pushSpeed    = overlapRatio * SEPARATION_SPEED;

            velocity[i].x += dir.x * pushSpeed;
            velocity[i].y += dir.y * pushSpeed;
            velocity[j].x -= dir.x * pushSpeed;
            velocity[j].y -= dir.y * pushSpeed;
        }
    }

    // 3) 속도 제한, 위치 적분 (고정 dt), 벽 충돌
    for (int i = 0; i < count; ++i)
    {
        Unit& u = units[i];
        // 위치 고수 유닛은 밀려나지 않는다 (상대 유닛만 밀린다).
        if (!IsMobile(u) || u.order == UnitOrder::Hold) continue;

        Vector2 v = velocity[i];
        const float speedSq = LengthSq(v);
        if (speedSq > UNIT_MAX_SPEED * UNIT_MAX_SPEED)
        {
            const float scale = UNIT_MAX_SPEED / std::sqrt(speedSq);
            v.x *= scale;
            v.y *= scale;
        }

        // 속도는 지상 평면에만 있다. 평면에서 민 뒤 그 지점의 지형 높이로 z를 맞춘다 —
        // 지상 유닛은 언제나 지면에 붙어 있으므로 z는 (x, y)에서 파생되는 값이다.
        // 나는 유닛은 벽 충돌을 건너뛰고 그 지점 지형 위 FLIGHT_HEIGHT에 떠 있는다.
        const Vector2 moved = Vector2{ u.position.x + v.x * dt, u.position.y + v.y * dt };
        if (IsFlying(u.kind))
        {
            u.position = Placed(world, u, moved);
            continue; // 막힐 일이 없으므로 경로 재계산 판정도 필요 없다
        }
        const Vector2 pushed = PushOutOfWalls(world.map, moved, XY(u.previousPosition), u.radius);
        u.position = Grounded(world, pushed);

        // 가야 하는데 제자리면(벽 모서리, 새로 생긴 건물) 경로를 다시 계산
        const bool blocked = world.map.Enabled() && wants[i] && !u.needsPath &&
                             FlatDist(u.position, u.navGoal) > u.radius * 3.0f &&
                             FlatDist(u.position, u.previousPosition) < StatsOf(u.kind).speed * dt * 0.25f;
        u.stuckTicks = blocked ? u.stuckTicks + 1 : 0;
        if (u.stuckTicks >= STUCK_TICKS)
        {
            u.stuckTicks = 0;
            u.path.clear();
            u.needsPath = true;
        }
    }
}

// ---------------------------------------------------------------------------
// 전투
// ---------------------------------------------------------------------------
void ResolveAttacks(World& world)
{
    struct Hit { UnitHandle victim; int damage; };
    std::vector<Hit> hits;

    for (Unit& u : world.units)
    {
        if (!IsMobile(u)) continue;
        if (u.cooldown > 0) --u.cooldown;
        if (u.cooldown > 0) continue;

        // 모함은 무장이 없다(공격 0): 교전은 전부 드론이 한다. 공격 명령을 받아도 쏘지 않는다.
        if (StatsOf(u.kind).damage <= 0) continue;
        const bool attacking = u.order == UnitOrder::Attack ||
                               (IsArmed(u.kind) &&
                                (u.order == UnitOrder::Idle || u.order == UnitOrder::Hold ||
                                 u.order == UnitOrder::AttackMove || u.order == UnitOrder::Patrol));
        if (!attacking) continue;

        const Unit* victim = Resolve(world, u.engage);
        if (victim == nullptr || !IsHostile(u, *victim) || !CanAttack(u, *victim) ||
            !InAttackRange(u, *victim))
            continue;

        hits.push_back({ u.engage, StatsOf(u.kind).damage });
        u.cooldown    = StatsOf(u.kind).cooldownTicks;
        u.attackTick  = world.tick + 1;
        u.attackPoint = victim->position;
    }

    // 피해를 모두 계산한 뒤 죽인다: 인덱스 순서가 승패를 가르지 않게
    for (const Hit& hit : hits)
    {
        if (Unit* v = Resolve(world, hit.victim))
        {
            v->hp -= hit.damage;
            v->hitTick = world.tick + 1;
        }
    }
    for (const Hit& hit : hits)
    {
        const Unit* v = Resolve(world, hit.victim);
        if (v != nullptr && v->hp <= 0) RemoveUnit(world, hit.victim);
    }
}

// ---------------------------------------------------------------------------
// 건설 / 생산 / 승패
// ---------------------------------------------------------------------------
void AdvanceConstruction(World& world)
{
    std::vector<char> worked(world.units.size(), 0);
    for (const Unit& u : world.units)
    {
        if (!u.alive || u.order != UnitOrder::Build) continue;
        const Unit* site = Resolve(world, u.targetUnit);
        if (site != nullptr && !site->complete && Touching(u, *site)) worked[u.targetUnit.index] = 1;
    }

    // 일꾼이 여럿 붙어도 건설 속도는 같다
    for (std::size_t i = 0; i < world.units.size(); ++i)
    {
        Unit& b = world.units[i];
        if (!worked[i]) continue;

        const KindStats& stats = StatsOf(b.kind);
        const int before = stats.maxHp * 9 / 10 * b.progress / stats.buildTicks;
        ++b.progress;
        b.hp = std::min(stats.maxHp, b.hp + stats.maxHp * 9 / 10 * b.progress / stats.buildTicks - before);
        if (b.progress >= stats.buildTicks)
        {
            b.complete = true;
            b.progress = 0;
        }
    }
}

void AdvanceProduction(World& world)
{
    const std::size_t count = world.units.size();
    for (std::size_t i = 0; i < count; ++i)
    {
        {
            Unit& b = world.units[i];
            if (!b.alive || !b.complete || b.queue.empty()) continue;
            if (++b.progress < StatsOf(b.queue.front()).buildTicks) continue;
        }

        // SpawnUnit이 배열을 재할당할 수 있으므로 값을 복사해 둔다
        const Unit      building = world.units[i];
        const UnitKind  kind     = building.queue.front();

        // 모함의 드론은 밖으로 나오지 않고 격납고에 실린다 (한도를 넘으면 그냥 버린다)
        if (building.kind == UnitKind::Carrier)
        {
            Unit& carrier = world.units[i];
            carrier.queue.erase(carrier.queue.begin());
            carrier.progress = 0;
            if (DroneTotal(world, HandleOf(world, static_cast<std::uint32_t>(i))) < CARRIER_DRONES_MAX)
                ++carrier.drones;
            continue;
        }
        const Rectangle r        = FootprintOf(building);
        const float     pad      = StatsOf(kind).radius + 2.0f;
        const Vector2   toward   = building.hasRally ? XY(building.rally)
                                                     : Vector2{ building.position.x, r.y + r.height + pad };
        const Vector2 edge{ ClampF(toward.x, r.x - pad, r.x + r.width + pad),
                            ClampF(toward.y, r.y - pad, r.y + r.height + pad) };
        const Vector2 exit = LengthSq(Vec2Sub(edge, XY(building.position))) < 1.0f
                                 ? Vector2{ building.position.x, r.y + r.height + pad } : edge;

        const UnitHandle born = SpawnUnit(world, NearestPassable(world.map, exit, StatsOf(kind).radius),
                                          kind, building.team);
        world.units[i].queue.erase(world.units[i].queue.begin());
        world.units[i].progress = 0;

        if (!building.hasRally) continue;

        Command rally = Command::Move({ born }, building.rally);
        // 집결 지점이 광산이면 일꾼은 바로 채집
        if (kind == UnitKind::Worker)
        {
            for (std::uint32_t m = 0; m < world.units.size(); ++m)
            {
                const Unit& mine = world.units[m];
                if (mine.alive && mine.kind == UnitKind::Mine && DistanceToBody(mine, building.rally) <= 0.0f)
                    rally = Command::Gather({ born }, HandleOf(world, m));
            }
        }
        ApplyCommand(world, rally);
    }
}

// ---------------------------------------------------------------------------
// 드론 항공모함
//  교전 상대가 사거리 안에 들어오면 격납고의 드론을 한 틱에 한 기씩 내보내고,
//  싸울 일이 없어져 드론이 모함에 다시 붙으면 거둬들인다.
//  드론은 모함에 매여 있어서, 모함이 떨어지면 함께 사라진다.
// ---------------------------------------------------------------------------
void UpdateCarriers(World& world)
{
    const std::uint32_t count = static_cast<std::uint32_t>(world.units.size());

    // 1) 모함별로 나가 있는 드론 수를 센다. 모함을 잃은 드론은 여기서 같이 사라진다.
    std::vector<int> launched(count, 0);
    for (std::uint32_t i = 0; i < count; ++i)
    {
        const Unit& d = world.units[i];
        if (!d.alive || d.kind != UnitKind::Drone) continue;
        if (Resolve(world, d.carrier) == nullptr) { RemoveUnit(world, HandleOf(world, i)); continue; }
        ++launched[d.carrier.index];
    }

    // 2) 가까이 붙은 드론을 거둔다 (모함도 드론도 지금 싸우고 있지 않을 때만)
    for (std::uint32_t i = 0; i < count; ++i)
    {
        const Unit& d = world.units[i];
        if (!d.alive || d.kind != UnitKind::Drone || Resolve(world, d.engage) != nullptr) continue;
        Unit* mother = Resolve(world, d.carrier);
        if (mother == nullptr || Resolve(world, mother->engage) != nullptr) continue;
        if (Distance(XY(d.position), XY(mother->position)) > mother->radius + DRONE_DOCK_RANGE) continue;

        ++mother->drones;
        --launched[d.carrier.index];
        RemoveUnit(world, HandleOf(world, i));
    }

    // 3) 교전 상대가 사거리 안이면 한 기씩 내보낸다 (SpawnUnit이 배열을 재할당할 수 있다)
    for (std::uint32_t i = 0; i < count; ++i)
    {
        if (!world.units[i].alive || world.units[i].kind != UnitKind::Carrier) continue;
        if (world.units[i].drones <= 0) continue;

        const Unit* enemy = Resolve(world, world.units[i].engage);
        if (enemy == nullptr || !InAttackRange(world.units[i], *enemy)) continue;

        // 모함 둘레에 고르게 흩어 놓는다 (같은 자리에 겹쳐 나오지 않게).
        // SpawnUnit이 배열을 재할당하므로 필요한 값은 미리 복사한다.
        const float   angle = (launched[i] + world.units[i].id) * 2.39996323f; // 황금각
        const float   reach = world.units[i].radius + 18.0f;
        const int     team  = world.units[i].team;
        // 모함이 맵 가장자리에 있으면 드론이 맵 밖에서 태어날 수 있다
        const Vector2 at = InsideMap(world.map,
                                     Vector2{ world.units[i].position.x + std::cos(angle) * reach,
                                              world.units[i].position.y + std::sin(angle) * reach },
                                     StatsOf(UnitKind::Drone).radius);

        const UnitHandle born = SpawnUnit(world, at, UnitKind::Drone, team);
        if (Unit* drone = Resolve(world, born)) drone->carrier = HandleOf(world, i);
        --world.units[i].drones;
        ++launched[i];
    }
}

void RemoveEmptyMines(World& world)
{
    for (std::uint32_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (u.alive && u.kind == UnitKind::Mine && u.resources <= 0) RemoveUnit(world, HandleOf(world, i));
    }
}

void CheckVictory(World& world)
{
    if (!world.matchActive || world.winner != 0) return;

    bool hasBase[3] = { false, false, false };
    for (const Unit& u : world.units)
    {
        if (u.alive && u.kind == UnitKind::Base) hasBase[u.team] = true;
    }
    if (!hasBase[TEAM_PLAYER] && !hasBase[TEAM_ENEMY]) world.winner = 3;
    else if (!hasBase[TEAM_PLAYER]) world.winner = TEAM_ENEMY;
    else if (!hasBase[TEAM_ENEMY]) world.winner = TEAM_PLAYER;
}

} // namespace

World CreateInitialWorld()
{
    // 월드 원점 주변에 4 x 2 = 8기를 두 줄로 배치한다.
    const int   columns = 4;
    const float spacing = 44.0f;
    const float originX = -(columns - 1) * 0.5f * spacing; // -66
    const float originY = -0.5f * spacing;                 // -22

    World world;
    world.units.reserve(INITIAL_UNIT_COUNT);

    for (int i = 0; i < INITIAL_UNIT_COUNT; ++i)
    {
        SpawnUnit(world, Vector2{ originX + (i % columns) * spacing, originY + (i / columns) * spacing });
    }
    return world;
}

void SimulateTick(World& world, float dt)
{
    ApplyDueCommands(world);

    world.targetGrid.Build(world.units, TARGET_CELL);

    std::vector<char> wants(world.units.size(), 0);
    std::vector<int>  scratch;
    for (std::uint32_t i = 0; i < world.units.size(); ++i)
    {
        Unit& u = world.units[i];
        if (!IsMobile(u)) continue;

        Vector2 goal{ 0.0f, 0.0f };
        if (!Decide(world, i, goal, scratch))
        {
            ResetNav(world.units[i]);
            continue;
        }
        wants[i] = 1;
        Navigate(world, world.units[i], goal);
    }

    ProcessPathRequests(world);
    MoveUnits(world, wants, dt);
    ResolveAttacks(world);
    AdvanceConstruction(world);
    AdvanceProduction(world);
    UpdateCarriers(world);
    RemoveEmptyMines(world);
    CheckVictory(world);

    ++world.tick;
    if (world.tick % VISIBILITY_INTERVAL == 0) UpdateVisibility(world);
}

} // namespace rts
