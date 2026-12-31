// ============================================================================
//  world.cpp - 개체 슬롯 관리, 경제 조회, 명령 큐
// ============================================================================
#include "core/world.h"

#include <algorithm>
#include <utility>

namespace rts
{

namespace
{

UnitHandle Allocate(World& world, Unit&& u)
{
    std::uint32_t index;
    if (world.freeSlots.empty())
    {
        index = static_cast<std::uint32_t>(world.units.size());
        world.units.emplace_back();
    }
    else
    {
        index = world.freeSlots.back();
        world.freeSlots.pop_back();
    }

    const std::uint32_t generation = world.units[index].generation; // 제거할 때 이미 올려 둔 값
    u.id         = world.nextId++;
    u.generation = generation;
    world.units[index] = std::move(u);
    return UnitHandle{ index, generation };
}

} // namespace

UnitHandle SpawnUnit(World& world, Vector2 position, UnitKind kind, int team)
{
    Unit u;
    u.kind             = kind;
    u.team             = static_cast<std::uint8_t>(team);
    u.hp               = StatsOf(kind).maxHp;
    u.radius           = StatsOf(kind).radius;
    if (kind == UnitKind::Carrier) u.drones = CARRIER_DRONES_START; // 완성될 때 이미 싣고 나온다
    // 지상 좌표를 받아 그 지점의 지면 높이에 올려놓는다 (나는 유닛은 그 위 FLIGHT_HEIGHT)
    Vector3 placed = world.map.OnGround(position);
    if (IsFlying(kind)) placed.z += FLIGHT_HEIGHT;
    u.position         = placed;
    u.previousPosition = placed;
    u.target           = placed;
    u.navGoal          = placed;
    return Allocate(world, std::move(u));
}

UnitHandle SpawnStructure(World& world, UnitKind kind, int team, int tileX, int tileY, bool complete)
{
    const KindStats& stats = StatsOf(kind);
    const float      half  = stats.tiles * 0.5f * TILE_SIZE;

    Unit u;
    u.kind      = kind;
    u.team      = static_cast<std::uint8_t>(team);
    u.radius    = 0.0f;
    u.tileX     = tileX;
    u.tileY     = tileY;
    u.complete  = complete;
    u.hp        = complete ? stats.maxHp : std::max(1, stats.maxHp / 10);
    u.resources = (kind == UnitKind::Mine) ? GetRules().mineAmount : 0;
    u.position  = world.map.OnGround(Vector2{ world.map.origin.x + tileX * TILE_SIZE + half,
                                              world.map.origin.y + tileY * TILE_SIZE + half });
    u.previousPosition = u.position;
    u.target           = u.position;
    u.rally            = u.position;

    world.map.SetOccupied(tileX, tileY, stats.tiles, true);
    return Allocate(world, std::move(u));
}

bool RemoveUnit(World& world, UnitHandle handle)
{
    Unit* u = Resolve(world, handle);
    if (u == nullptr) return false;

    if (IsStructure(u->kind))
    {
        world.map.SetOccupied(u->tileX, u->tileY, StatsOf(u->kind).tiles, false);
    }
    u->alive = false;
    ++u->generation; // 이 슬롯을 가리키던 핸들은 모두 무효
    u->waypoints.clear();
    u->path.clear();
    u->queue.clear();
    world.freeSlots.push_back(handle.index);
    return true;
}

const Unit* Resolve(const World& world, UnitHandle handle)
{
    if (handle.index >= world.units.size()) return nullptr;

    const Unit& u = world.units[handle.index];
    return (u.alive && u.generation == handle.generation) ? &u : nullptr;
}

Unit* Resolve(World& world, UnitHandle handle)
{
    return const_cast<Unit*>(Resolve(static_cast<const World&>(world), handle));
}

UnitHandle HandleOf(const World& world, std::uint32_t index)
{
    return UnitHandle{ index, world.units[index].generation };
}

std::vector<UnitHandle> AliveUnits(const World& world)
{
    std::vector<UnitHandle> handles;
    for (std::uint32_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (u.alive && !IsStructure(u.kind)) handles.push_back(HandleOf(world, i));
    }
    return handles;
}

int AliveCount(const World& world)
{
    return static_cast<int>(world.units.size() - world.freeSlots.size());
}

int SupplyUsed(const World& world, int team)
{
    int used = 0;
    for (const Unit& u : world.units)
    {
        if (!u.alive || u.team != team) continue;
        used += StatsOf(u.kind).supplyUsed;
        for (UnitKind queued : u.queue) used += StatsOf(queued).supplyUsed;
    }
    return used;
}

int SupplyCap(const World& world, int team)
{
    int cap = 0;
    for (const Unit& u : world.units)
    {
        if (u.alive && u.team == team && u.complete) cap += StatsOf(u.kind).supplyProvided;
    }
    return std::min(cap, GetRules().maxSupply);
}

int DroneTotal(const World& world, const Unit& carrier)
{
    if (carrier.kind != UnitKind::Carrier) return 0;
    int out = 0;
    for (const Unit& u : world.units)
    {
        if (!u.alive || u.kind != UnitKind::Drone) continue;
        const Unit* mother = Resolve(world, u.carrier);
        if (mother != nullptr && mother->id == carrier.id) ++out; // id는 재사용하지 않는다
    }
    return carrier.drones + out;
}

int DroneTotal(const World& world, UnitHandle carrier)
{
    const Unit* c = Resolve(world, carrier);
    return c == nullptr ? 0 : DroneTotal(world, *c);
}

const char* TrainError(const World& world, UnitHandle building, UnitKind kind)
{
    const Unit* b = Resolve(world, building);
    if (b == nullptr) return "건물이 없습니다";
    const bool canTrain = (b->kind == UnitKind::Base && kind == UnitKind::Worker) ||
                          (b->kind == UnitKind::Barracks &&
                           (kind == UnitKind::Soldier || kind == UnitKind::Marine)) ||
                          (b->kind == UnitKind::Airfield &&
                           (kind == UnitKind::Fighter || kind == UnitKind::Carrier)) ||
                          (b->kind == UnitKind::Carrier && kind == UnitKind::Drone);
    if (!canTrain) return "이 건물에서는 생산할 수 없습니다";
    if (!b->complete) return "아직 공사 중입니다";
    if (static_cast<int>(b->queue.size()) >= MAX_QUEUE) return "생산 대기열이 가득 찼습니다";
    // 드론은 모함의 격납고에 들어간다: 이미 낸 드론 + 격납 + 대기열이 한도를 넘을 수 없다
    if (kind == UnitKind::Drone && DroneTotal(world, building) + static_cast<int>(b->queue.size()) >=
                                       CARRIER_DRONES_MAX)
        return "격납고가 가득 찼습니다";
    if (world.minerals[b->team] < StatsOf(kind).cost) return "광물이 부족합니다";
    if (SupplyUsed(world, b->team) + StatsOf(kind).supplyUsed > SupplyCap(world, b->team))
        return "인구 한도입니다 (보급고를 지으세요)";
    return nullptr;
}

TileCoord FootprintTile(const TileMap& map, UnitKind kind, Vector2 center)
{
    const float half = StatsOf(kind).tiles * 0.5f * TILE_SIZE;
    return map.TileAt(Vector2{ center.x - half + TILE_SIZE * 0.5f, center.y - half + TILE_SIZE * 0.5f });
}

const char* BuildError(const World& world, int team, UnitKind kind, Vector2 center)
{
    if (kind != UnitKind::Barracks && kind != UnitKind::Airfield && kind != UnitKind::Depot &&
        kind != UnitKind::Base)
        return "지을 수 없는 건물입니다";
    if (!world.map.Enabled()) return "맵이 없습니다";
    if (world.minerals[team] < StatsOf(kind).cost) return "광물이 부족합니다";

    const TileCoord t    = FootprintTile(world.map, kind, center);
    const int       size = StatsOf(kind).tiles;
    for (int y = t.y; y < t.y + size; ++y)
        for (int x = t.x; x < t.x + size; ++x)
            if (!world.map.Passable(x, y)) return "여기에는 지을 수 없습니다";
    return nullptr;
}

bool IsHostile(const Unit& a, const Unit& b)
{
    return a.team != TEAM_NEUTRAL && b.team != TEAM_NEUTRAL && a.team != b.team;
}

void EnqueueCommand(World& world, Command command)
{
    if (command.tick < world.tick) command.tick = world.tick;
    world.pending.push_back(std::move(command));
}

} // namespace rts
