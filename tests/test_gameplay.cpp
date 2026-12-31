// ============================================================================
//  test_gameplay.cpp - 맵/경로탐색, 전투, 경제/생산, AI/승패 테스트
// ============================================================================
#include "test_framework.h"
#include "test_helpers.h"

#include "core/ai.h"
#include "core/match.h"
#include "core/pathfinding.h"

#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace
{

// 문자열 그림으로 맵을 만든다 ('#' 벽)
TileMap Draw(std::initializer_list<const char*> rows)
{
    TileMap map = MakeTileMap(static_cast<int>(std::strlen(*rows.begin())), static_cast<int>(rows.size()));
    int y = 0;
    for (const char* row : rows)
    {
        for (int x = 0; row[x] != '\0'; ++x) map.walls[y * map.width + x] = (row[x] == '#') ? 1 : 0;
        ++y;
    }
    return map;
}

// 고도가 있는 맵을 문자열 그림으로 만든다 ('a'~'j' = 고도 0~9)
TileMap DrawHeight(std::initializer_list<const char*> rows)
{
    TileMap map = MakeTileMap(static_cast<int>(std::strlen(*rows.begin())), static_cast<int>(rows.size()));
    int y = 0;
    for (const char* row : rows)
    {
        for (int x = 0; row[x] != '\0'; ++x)
            map.levels[y * map.width + x] = static_cast<std::uint8_t>(row[x] - 'a');
        ++y;
    }
    return map;
}

Vector2 At(const TileMap& map, int x, int y) { return map.CenterOf(TileCoord{ x, y }); }

World Field(int width, int height)
{
    World world;
    world.map = MakeTileMap(width, height);
    return world;
}

int CountKind(const World& world, UnitKind kind, int team)
{
    int n = 0;
    for (const Unit& u : world.units)
        if (u.alive && u.kind == kind && u.team == team) ++n;
    return n;
}

bool InWall(const World& world, const Unit& u)
{
    return !CircleClear(world.map, XY(u.position), u.radius - 1.0f);
}

MapData DefaultMap()
{
    std::ifstream file(std::string(RTS_ASSET_DIR) + "/maps/default.txt");
    std::ostringstream text;
    text << file.rdbuf();
    MapData     data;
    std::string error;
    if (!ParseMap(text.str(), data, error)) std::printf("    map error: %s\n", error.c_str());
    return data;
}

} // namespace

// ---------------------------------------------------------------------------
// 단계 2: 맵 / 경로탐색
// ---------------------------------------------------------------------------
TEST(Map_ParseReadsTilesAndRejectsBadInput)
{
    MapData data;
    std::string error;
    CHECK(ParseMap("1..#\n....\n.$.2\n", data, error));
    CHECK(data.map.width == 4 && data.map.height == 3);
    CHECK(data.map.IsWall(3, 0));
    CHECK(data.mines.size() == 1 && data.mines[0].x == 1);
    CHECK(data.starts[1].x == 3 && data.starts[1].y == 2);

    CHECK(!ParseMap("1.\n.2.\n", data, error));
    CHECK(!ParseMap("1x\n.2\n", data, error));
    CHECK(!ParseMap("..\n.2\n", data, error));
}

TEST(Path_GoesAroundWall)
{
    const TileMap map = Draw({ "..........",
                               "....#.....",
                               "....#.....",
                               "....#.....",
                               "....#.....",
                               "..........", });
    const PathResult route = FindPath(map, At(map, 1, 2), At(map, 8, 2), UNIT_RADIUS);
    CHECK(route.reached);
    CHECK(route.points.size() >= 2); // 직선이 아니다

    Vector2 from = At(map, 1, 2);
    for (Vector2 p : route.points)
    {
        CHECK(LineClear(map, from, p, UNIT_RADIUS * 0.9f));
        from = p;
    }
    CHECK_NEAR(from.x, At(map, 8, 2).x, 1e-3);
}

TEST(Path_UnreachableGoalEndsNearby)
{
    const TileMap map = Draw({ ".......",
                               "...###.",
                               "...#.#.",
                               "...###.",
                               ".......", });
    const Vector2 goal = At(map, 4, 2);
    const PathResult route = FindPath(map, At(map, 0, 2), goal, UNIT_RADIUS);
    CHECK(!route.reached);
    CHECK(!route.points.empty());
    CHECK(Dist(route.points.back(), goal) <= TILE_SIZE * 2.0f + 1.0f);
}

TEST(Move_UnreachableDestinationStopsAtClosestSpot)
{
    World world;
    world.map = Draw({ ".......",
                       "...###.",
                       "...#.#.",
                       "...###.",
                       ".......", });
    SpawnUnit(world, At(world.map, 0, 2));
    EnqueueCommand(world, Command::Move(AliveUnits(world), At(world.map, 4, 2)));
    RunTicks(world, 100);

    const Unit& u = world.units[0];
    CHECK(!InWall(world, u));
    CHECK(Dist(u.position, u.target) <= ARRIVE_RADIUS + 0.5f);
    CHECK(Dist(u.position, At(world.map, 4, 2)) <= TILE_SIZE * 2.0f + 1.0f);
}

TEST(Move_BlockedDestinationUsesNearestOpenTile)
{
    World world;
    world.map = Draw({ ".....", "..#..", "....." });
    SpawnUnit(world, At(world.map, 0, 1));
    EnqueueCommand(world, Command::Move(AliveUnits(world), At(world.map, 2, 1)));
    RunTicks(world, 60);
    CHECK(!InWall(world, world.units[0]));
    CHECK(Dist(world.units[0].position, At(world.map, 2, 1)) <= TILE_SIZE + 1.0f);
}

TEST(Move_GroupPassesNarrowGapWithoutEnteringWalls)
{
    World world;
    world.map = Draw({ "............#............",
                       "............#............",
                       "............#............",
                       "............#............",
                       "............#............",
                       "............#............",
                       ".........................",
                       "............#............",
                       "............#............",
                       "............#............",
                       "............#............",
                       "............#............", });
    for (int i = 0; i < 12; ++i)
        SpawnUnit(world, At(world.map, 2 + i % 4, 1 + i / 4));
    EnqueueCommand(world, Command::Move(AliveUnits(world), At(world.map, 19, 2)));

    for (int t = 0; t < 20 * 20; ++t)
    {
        SimulateTick(world, FIXED_DT);
        for (const Unit& u : world.units) CHECK(world.map.Passable(world.map.TileAt(XY(u.position)).x,
                                                                  world.map.TileAt(XY(u.position)).y));
    }
    for (const Unit& u : world.units) CHECK(Dist(u.position, u.target) <= 4.0f);
}

TEST(Move_PushedUnitDoesNotEnterWall)
{
    // 벽에 붙은 유닛을 위치 고수 유닛이 벽 쪽으로 밀어낸다
    World world;
    world.map = Draw({ ".....", ".....", "#####" });
    const float wallTop = world.map.origin.y + 2 * TILE_SIZE;
    SpawnUnit(world, Vector2{ 0.0f, wallTop - UNIT_RADIUS - 8.0f });
    SpawnUnit(world, Vector2{ 0.0f, wallTop - UNIT_RADIUS });
    EnqueueCommand(world, Command::Hold({ HandleOf(world, 0) }));
    RunTicks(world, 60);
    CHECK(world.units[1].position.y <= wallTop - UNIT_RADIUS + 0.01f);
}

TEST(Path_RequestsAreLimitedPerTick)
{
    // 리더 경로에 합류할 수 없는 유닛 100기가 한꺼번에 경로를 요청한다
    World world = Field(60, 20);
    for (int y = 0; y < 18; ++y) world.map.walls[y * 60 + 30] = 1;
    for (int i = 0; i < 100; ++i)
    {
        SpawnUnit(world, At(world.map, 2 + i % 10, 2 + i / 10));
        Unit& u = world.units.back();
        SetTarget(u, At(world.map, 50, 5).x, At(world.map, 50, 5).y);
    }
    SimulateTick(world, FIXED_DT);
    int waiting = 0;
    for (const Unit& u : world.units) waiting += u.needsPath ? 1 : 0;
    CHECK(waiting == 100 - MAX_PATHS_PER_TICK);

    // 나머지도 차례로 처리돼 모두 출발한다 (붐비면 다시 요청할 수는 있다)
    const std::vector<Unit> before = world.units;
    RunTicks(world, 100 / MAX_PATHS_PER_TICK + 2);
    for (std::size_t i = 0; i < before.size(); ++i)
        CHECK(Dist(world.units[i].position, before[i].position) > 1.0f);
}

// ---------------------------------------------------------------------------
// 단계 3: 전투
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// 지형 높이 (3D)
// ---------------------------------------------------------------------------
TEST(Terrain_UnitRidesTheGroundSurface)
{
    World world;
    world.map = DrawHeight({ "aaaabbbb", "aaaabbbb", "aaaabbbb" }); // 오른쪽 절반이 한 단 높다
    const UnitHandle h = SpawnUnit(world, At(world.map, 0, 1));

    // 생성 직후부터 지면에 붙어 있어야 한다
    const Unit* u = Resolve(world, h);
    CHECK_NEAR(u->position.z, world.map.HeightAt(XY(u->position)), 1e-4);
    const float startZ = u->position.z;

    EnqueueCommand(world, Command::Move({ h }, At(world.map, 7, 1)));
    RunTicks(world, 20 * 12);

    u = Resolve(world, h);
    CHECK(u->position.z > startZ);                                    // 언덕을 올라갔다
    CHECK_NEAR(u->position.z, world.map.HeightAt(XY(u->position)), 1e-3); // 떠 있거나 파묻히지 않는다
}

TEST(Terrain_PlateauTopIsFlatAndCliffIsAHardStep)
{
    // 왼쪽 평지(고도 0) | 오른쪽 대지(고도 2). 2단계 차이라 절벽이다.
    World world;
    world.map = DrawHeight({ "aaaacccc", "aaaacccc", "aaaacccc" });
    const TileMap& m = world.map;

    // 대지 윗면은 평평해야 한다 — 꼭짓점 평균으로 비스듬히 깎이면 수직 절벽을 그릴 수 없다.
    const float top = 2 * TILE_HEIGHT_STEP;
    for (int x = 4; x < 8; ++x) CHECK_NEAR(m.HeightAt(At(m, x, 1)), top, 1e-3);
    // 평지 쪽도 절벽에 접한 칸까지 평평하게 0이어야 한다
    for (int x = 0; x < 4; ++x) CHECK_NEAR(m.HeightAt(At(m, x, 1)), 0.0f, 1e-3);

    // 경계를 가로지르면 중간 높이 없이 한 번에 뛴다 (= 수직 단차)
    const float edge = m.origin.x + 4 * TILE_SIZE;
    CHECK_NEAR(m.HeightAt(Vector2{ edge - 1.0f, At(m, 0, 1).y }), 0.0f, 1e-3);
    CHECK_NEAR(m.HeightAt(Vector2{ edge + 1.0f, At(m, 0, 1).y }), top, 1e-3);
}

TEST(Terrain_RampStaysSmooth)
{
    // 고도 0 -> 1 -> 2: 모두 1단계 차이라 절벽이 아니고, 걸어 올라갈 수 있는 경사로다.
    World world;
    world.map = DrawHeight({ "aabbcc", "aabbcc", "aabbcc" });
    const TileMap& m = world.map;

    // 경사로는 평평하게 끊기지 않고 부드럽게 이어져야 한다 (가로지르며 단조 증가)
    float previous = -1.0f;
    int   rises    = 0;
    for (int step = 0; step <= 40; ++step)
    {
        const float x = m.origin.x + (0.5f + step * 5.0f / 40.0f) * TILE_SIZE;
        const float h = m.HeightAt(Vector2{ x, At(m, 0, 1).y });
        CHECK(h >= previous - 1e-4f);              // 내려가지 않는다
        if (h > previous + 1e-4f) ++rises;
        previous = h;
    }
    CHECK(rises > 10); // 계단 두 칸이 아니라 연속적으로 올라간다
    CHECK_NEAR(previous, 2 * TILE_HEIGHT_STEP, 1.0f);
}

TEST(Terrain_CliffBlocksPathButRampDoesNot)
{
    // pass 0 = 고도차 3(절벽, 통행 불가) / pass 1 = 고도차 1(경사, 통행 가능)
    for (int pass = 0; pass < 2; ++pass)
    {
        const char* high = (pass == 0) ? "aaaaaadddddd" : "aaaaaabbbbbb";
        World world;
        world.map = DrawHeight({ high, high, high, high, high });

        const UnitHandle h = SpawnUnit(world, At(world.map, 1, 2));
        EnqueueCommand(world, Command::Move({ h }, At(world.map, 10, 2)));
        RunTicks(world, 20 * 25);

        const Unit*  u    = Resolve(world, h);
        const float  edge = world.map.origin.x + 6 * TILE_SIZE; // 고도가 바뀌는 경계
        if (pass == 0) CHECK(u->position.x < edge);             // 절벽에 막혀 넘어가지 못한다
        else CHECK(Dist(u->position, At(world.map, 10, 2)) <= WAYPOINT_RADIUS + 1.0f);
    }
}

// ---------------------------------------------------------------------------
// 공중 유닛 (전투기)
// ---------------------------------------------------------------------------
TEST(Air_FighterFliesAtFixedHeightAboveTerrain)
{
    World world;
    world.map = DrawHeight({ "aaaacccc", "aaaacccc", "aaaacccc" }); // 오른쪽 절반이 두 단 높다
    const UnitHandle h = SpawnUnit(world, At(world.map, 0, 1), UnitKind::Fighter);

    // 생성 직후부터 지형 위 FLIGHT_HEIGHT에 떠 있어야 한다
    const Unit* u = Resolve(world, h);
    CHECK_NEAR(u->position.z, world.map.HeightAt(XY(u->position)) + FLIGHT_HEIGHT, 1e-3);
    const float startZ = u->position.z;

    EnqueueCommand(world, Command::Move({ h }, At(world.map, 7, 1)));
    RunTicks(world, 20 * 12);

    u = Resolve(world, h);
    CHECK(Dist(u->position, At(world.map, 7, 1)) <= WAYPOINT_RADIUS + 1.0f);
    CHECK(u->position.z > startZ); // 지형을 따라 같이 올라간다
    CHECK_NEAR(u->position.z, world.map.HeightAt(XY(u->position)) + FLIGHT_HEIGHT, 1e-3);
}

TEST(Air_FighterCrossesCliffsAndWalls)
{
    // 지상 유닛을 막는 지형 두 가지. 전투기는 둘 다 그냥 지나가야 한다.
    for (int pass = 0; pass < 2; ++pass)
    {
        World world;
        if (pass == 0)
        {
            const char* high = "aaaaaadddddd"; // 고도차 3 = 절벽
            world.map = DrawHeight({ high, high, high, high, high });
        }
        else
        {
            world.map = Draw({ "............", "............", "......#.....", "......#.....", "......#....." });
        }

        const UnitHandle h = SpawnUnit(world, At(world.map, 1, 2), UnitKind::Fighter);
        EnqueueCommand(world, Command::Move({ h }, At(world.map, 10, 2)));
        RunTicks(world, 20 * 25);

        const Unit* u = Resolve(world, h);
        CHECK(Dist(u->position, At(world.map, 10, 2)) <= WAYPOINT_RADIUS + 1.0f);
        CHECK(u->path.empty() && !u->needsPath); // 경로탐색을 아예 쓰지 않는다
    }
}

TEST(Air_FliersStayInsideTheMap)
{
    // 나는 유닛은 벽에 막히지 않는다. 맵 경계도 벽이 아니므로 따로 가두지 않으면 밖으로 나간다.
    World world = Field(20, 15);
    for (UnitKind kind : { UnitKind::Fighter, UnitKind::Carrier })
    {
        const UnitHandle h = SpawnUnit(world, At(world.map, 10, 7), kind);
        const Vector2    lo = world.map.Min(), hi = world.map.Max();
        // 맵 바깥 멀리로 이동 명령
        EnqueueCommand(world, Command::Move({ h }, Vector2{ hi.x + 2000.0f, hi.y + 2000.0f }));
        RunTicks(world, 20 * 40);

        const Unit* u = Resolve(world, h);
        CHECK(u->position.x >= lo.x && u->position.x <= hi.x);
        CHECK(u->position.y >= lo.y && u->position.y <= hi.y);
        const TileCoord t = world.map.TileAt(XY(u->position));
        CHECK(world.map.InBounds(t.x, t.y));
        RemoveUnit(world, h);
    }
}

TEST(Air_SoldierCannotShootAirButMarineCan)
{
    // 지상 보병 중 대공 사격이 되는 것은 해병뿐이다. 병사는 머리 위 전투기를 건드리지 못한다.
    for (UnitKind ground : { UnitKind::Soldier, UnitKind::Marine })
    {
        World            world;
        const UnitHandle shooter = SpawnUnit(world, Vector2{ 0.0f, 0.0f }, ground, TEAM_PLAYER);
        const UnitHandle fighter = SpawnUnit(world, Vector2{ 30.0f, 0.0f }, UnitKind::Fighter, TEAM_ENEMY);
        EnqueueCommand(world, Command::Hold({ shooter })); // 쫓아가지 않고 사거리 안의 적만 친다

        CHECK(Resolve(world, fighter)->position.z >= FLIGHT_HEIGHT - 1e-3);
        RunTicks(world, 60);
        if (ground == UnitKind::Soldier) CHECK(Resolve(world, fighter)->hp == StatsOf(UnitKind::Fighter).maxHp);
        else CHECK(Resolve(world, fighter)->hp < StatsOf(UnitKind::Fighter).maxHp);
        // 전투기는 어느 쪽이든 지상을 친다 (일방적으로 맞기만 하는 쪽은 병사다)
        CHECK(Resolve(world, shooter)->hp < StatsOf(ground).maxHp);
    }
}

TEST(Air_SoldierIgnoresAnAttackOrderOnAFlier)
{
    // 칠 수 없는 상대를 지정하면 끝없이 쫓아다니지 않고 명령을 버린다
    World            world   = Field(40, 30);
    const UnitHandle soldier = SpawnUnit(world, At(world.map, 5, 5), UnitKind::Soldier, TEAM_PLAYER);
    const UnitHandle fighter = SpawnUnit(world, At(world.map, 25, 20), UnitKind::Fighter, TEAM_ENEMY);
    const Vector3    start   = Resolve(world, soldier)->position;

    EnqueueCommand(world, Command::Attack({ soldier }, fighter));
    RunTicks(world, 20 * 10);
    CHECK(Resolve(world, soldier)->order != UnitOrder::Attack);
    CHECK(Dist(Resolve(world, soldier)->position, start) < TILE_SIZE); // 쫓아가지 않았다
    CHECK(Resolve(world, fighter)->hp == StatsOf(UnitKind::Fighter).maxHp);
}

TEST(Air_MarineStillFightsOnTheGround)
{
    World            world = Field(30, 20);
    SpawnUnit(world, At(world.map, 5, 5), UnitKind::Marine, TEAM_PLAYER);
    const UnitHandle enemy = SpawnUnit(world, At(world.map, 7, 5), UnitKind::Soldier, TEAM_ENEMY);
    RunTicks(world, 60);
    CHECK(Resolve(world, enemy) == nullptr || Resolve(world, enemy)->hp < StatsOf(UnitKind::Soldier).maxHp);
}

TEST(Air_DronesAndCarriersAlsoNeedAntiAir)
{
    // 전투기만이 아니라 드론·모함도 공중이다: 병사는 못 치고 해병은 친다
    for (UnitKind ground : { UnitKind::Soldier, UnitKind::Marine })
    {
        // (1) 드론. 모함은 멀리 둔다 — 모함 곁에 있으면 바로 다시 실려 사라진다.
        {
            World world = Field(40, 30);
            SpawnUnit(world, At(world.map, 5, 5), ground, TEAM_PLAYER);
            const UnitHandle carrier = SpawnUnit(world, At(world.map, 20, 20), UnitKind::Carrier, TEAM_ENEMY);
            Resolve(world, carrier)->drones = 0; // 추가 출격은 이 테스트의 관심사가 아니다
            const UnitHandle drone = SpawnUnit(world, At(world.map, 6, 5), UnitKind::Drone, TEAM_ENEMY);
            Resolve(world, drone)->carrier = carrier; // 모함이 없는 드론은 바로 사라진다
            RunTicks(world, 40);

            const Unit* d = Resolve(world, drone);
            if (ground == UnitKind::Soldier) CHECK(d != nullptr && d->hp == StatsOf(UnitKind::Drone).maxHp);
            else CHECK(d == nullptr || d->hp < StatsOf(UnitKind::Drone).maxHp);
        }
        // (2) 모함
        {
            World world = Field(40, 30);
            SpawnUnit(world, At(world.map, 5, 5), ground, TEAM_PLAYER);
            const UnitHandle carrier = SpawnUnit(world, At(world.map, 6, 5), UnitKind::Carrier, TEAM_ENEMY);
            Resolve(world, carrier)->drones = 0; // 드론 반격 없이 모함만 본다
            RunTicks(world, 40);

            const Unit* c = Resolve(world, carrier);
            if (ground == UnitKind::Soldier) CHECK(c != nullptr && c->hp == StatsOf(UnitKind::Carrier).maxHp);
            else CHECK(c == nullptr || c->hp < StatsOf(UnitKind::Carrier).maxHp);
        }
    }
}

TEST(Air_GroundAndAirDoNotPushEachOther)
{
    // 같은 지상 좌표에 겹쳐 두어도 층이 다르면 서로 밀어내지 않는다
    World world;
    SpawnUnit(world, Vector2{ 0.0f, 0.0f }, UnitKind::Soldier, TEAM_PLAYER);
    SpawnUnit(world, Vector2{ 0.0f, 0.0f }, UnitKind::Fighter, TEAM_PLAYER);
    RunTicks(world, 40);
    CHECK_NEAR(world.units[0].position.x, 0.0f, 1e-3);
    CHECK_NEAR(world.units[0].position.y, 0.0f, 1e-3);
    CHECK_NEAR(world.units[1].position.x, 0.0f, 1e-3);
    CHECK_NEAR(world.units[1].position.y, 0.0f, 1e-3);
}

TEST(Air_OnlyAirfieldTrainsFighters)
{
    World            world    = Field(30, 20);
    const UnitHandle barracks = SpawnStructure(world, UnitKind::Barracks, TEAM_PLAYER, 4, 4);
    const UnitHandle airfield = SpawnStructure(world, UnitKind::Airfield, TEAM_PLAYER, 12, 4);
    SpawnStructure(world, UnitKind::Base, TEAM_PLAYER, 20, 4); // 인구 한도
    world.minerals[TEAM_PLAYER] = 1000;

    CHECK(TrainError(world, barracks, UnitKind::Fighter) != nullptr);
    CHECK(TrainError(world, airfield, UnitKind::Soldier) != nullptr);
    CHECK(TrainError(world, airfield, UnitKind::Fighter) == nullptr);

    EnqueueCommand(world, Command::Train(airfield, UnitKind::Fighter));
    RunTicks(world, StatsOf(UnitKind::Fighter).buildTicks + 2);
    CHECK(CountKind(world, UnitKind::Fighter, TEAM_PLAYER) == 1);

    // 공항에서 나온 전투기도 바로 하늘에 떠 있다
    for (const Unit& u : world.units)
        if (u.alive && u.kind == UnitKind::Fighter)
            CHECK_NEAR(u.position.z, world.map.HeightAt(XY(u.position)) + FLIGHT_HEIGHT, 1e-3);
}

// ---------------------------------------------------------------------------
// 드론 항공모함
// ---------------------------------------------------------------------------
TEST(Carrier_StartsLoadedWithFiveDrones)
{
    World            world = Field(30, 20);
    const UnitHandle c     = SpawnUnit(world, At(world.map, 10, 10), UnitKind::Carrier);
    CHECK(Resolve(world, c)->drones == CARRIER_DRONES_START);
    CHECK(DroneTotal(world, c) == CARRIER_DRONES_START);

    // 적이 없으면 한 기도 나오지 않는다
    RunTicks(world, 40);
    CHECK(CountKind(world, UnitKind::Drone, TEAM_PLAYER) == 0);
    CHECK(Resolve(world, c)->drones == CARRIER_DRONES_START);
}

TEST(Carrier_LaunchesDronesAtEnemyThenRecoversThem)
{
    World            world  = Field(40, 30);
    const UnitHandle c      = SpawnUnit(world, At(world.map, 10, 10), UnitKind::Carrier, TEAM_PLAYER);
    const UnitHandle target = SpawnUnit(world, At(world.map, 13, 10), UnitKind::Soldier, TEAM_ENEMY);

    RunTicks(world, 20);
    CHECK(CountKind(world, UnitKind::Drone, TEAM_PLAYER) == CARRIER_DRONES_START); // 전부 출격
    CHECK(Resolve(world, c)->drones == 0);                                         // 격납고는 비었다
    CHECK(DroneTotal(world, c) == CARRIER_DRONES_START);                           // 합계는 그대로
    CHECK(Resolve(world, target)->hp < StatsOf(UnitKind::Soldier).maxHp);          // 드론이 때린다

    // 적이 사라지면 모함으로 돌아와 다시 실린다
    RemoveUnit(world, target);
    RunTicks(world, 20 * 15);
    CHECK(CountKind(world, UnitKind::Drone, TEAM_PLAYER) == 0);
    CHECK(Resolve(world, c)->drones == CARRIER_DRONES_START);
}

TEST(Carrier_DronesVanishWithTheirCarrier)
{
    World            world = Field(40, 30);
    const UnitHandle c     = SpawnUnit(world, At(world.map, 10, 10), UnitKind::Carrier, TEAM_PLAYER);
    SpawnUnit(world, At(world.map, 13, 10), UnitKind::Soldier, TEAM_ENEMY);
    RunTicks(world, 20);
    CHECK(CountKind(world, UnitKind::Drone, TEAM_PLAYER) > 0);

    RemoveUnit(world, c);
    SimulateTick(world, FIXED_DT);
    CHECK(CountKind(world, UnitKind::Drone, TEAM_PLAYER) == 0); // 모함을 잃으면 함께 사라진다
}

TEST(Carrier_BaysFillByProductionAndCapAtTen)
{
    World            world = Field(30, 20);
    SpawnStructure(world, UnitKind::Base, TEAM_PLAYER, 20, 4); // 인구
    const UnitHandle c     = SpawnUnit(world, At(world.map, 10, 10), UnitKind::Carrier, TEAM_PLAYER);
    world.minerals[TEAM_PLAYER] = 10000;

    // 기본 5기 + 생산으로 5기 더 = 10기
    for (int n = CARRIER_DRONES_START; n < CARRIER_DRONES_MAX; ++n)
    {
        CHECK(TrainError(world, c, UnitKind::Drone) == nullptr);
        EnqueueCommand(world, Command::Train(c, UnitKind::Drone));
        RunTicks(world, StatsOf(UnitKind::Drone).buildTicks + 2);
        CHECK(Resolve(world, c)->drones == n + 1);
    }
    CHECK(DroneTotal(world, c) == CARRIER_DRONES_MAX);
    CHECK(TrainError(world, c, UnitKind::Drone) != nullptr); // 격납고가 가득 찼다
    CHECK(CountKind(world, UnitKind::Drone, TEAM_PLAYER) == 0); // 생산한 드론은 밖으로 나오지 않는다
}

TEST(Carrier_HasNoWeaponOfItsOwn)
{
    World            world  = Field(40, 30);
    const UnitHandle c      = SpawnUnit(world, At(world.map, 10, 10), UnitKind::Carrier, TEAM_PLAYER);
    const UnitHandle target = SpawnUnit(world, At(world.map, 13, 10), UnitKind::Soldier, TEAM_ENEMY);
    Resolve(world, c)->drones = 0; // 격납고를 비워 두면 때릴 수단이 없다
    EnqueueCommand(world, Command::Attack({ c }, target));

    RunTicks(world, 60);
    CHECK(CountKind(world, UnitKind::Drone, TEAM_PLAYER) == 0);
    CHECK(Resolve(world, target)->hp == StatsOf(UnitKind::Soldier).maxHp);
}

TEST(Combat_NoAttackOutOfRangeWhenHolding)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    SpawnUnit(world, Vector2{ 150.0f, 0.0f }, UnitKind::Worker, TEAM_ENEMY);
    EnqueueCommand(world, Command::Hold({ HandleOf(world, 0) }));
    RunTicks(world, 40);
    CHECK(world.units[1].hp == StatsOf(UnitKind::Worker).maxHp);
    CHECK_NEAR(world.units[0].position.x, 0.0f, 1e-4);
}

TEST(Combat_CooldownLimitsDamage)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    SpawnUnit(world, Vector2{ 60.0f, 0.0f }, UnitKind::Soldier, TEAM_ENEMY);
    EnqueueCommand(world, Command::Hold({ HandleOf(world, 1) }));
    const KindStats& s = StatsOf(UnitKind::Soldier);

    RunTicks(world, s.cooldownTicks);
    CHECK(world.units[1].hp == s.maxHp - s.damage); // 한 번만
    RunTicks(world, s.cooldownTicks);
    CHECK(world.units[1].hp == s.maxHp - s.damage * 2);
}

TEST(Combat_RetargetsAfterTargetDies)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    const UnitHandle first  = SpawnUnit(world, Vector2{ 60.0f, 0.0f }, UnitKind::Worker, TEAM_ENEMY);
    const UnitHandle second = SpawnUnit(world, Vector2{ 0.0f, 150.0f }, UnitKind::Worker, TEAM_ENEMY);
    EnqueueCommand(world, Command::Attack({ HandleOf(world, 0) }, first));
    RunTicks(world, 20 * 15);
    CHECK(Resolve(world, first) == nullptr);
    CHECK(Resolve(world, second) == nullptr);
}

TEST(Combat_AttackMoveEngagesButMoveDoesNot)
{
    for (int pass = 0; pass < 2; ++pass)
    {
        World world = MakeWorld({ { 0.0f, 0.0f } });
        const UnitHandle enemy = SpawnUnit(world, Vector2{ 300.0f, 90.0f }, UnitKind::Worker, TEAM_ENEMY);
        const auto mine = std::vector<UnitHandle>{ HandleOf(world, 0) };
        EnqueueCommand(world, pass == 0 ? Command::Move(mine, Vector2{ 700.0f, 0.0f })
                                        : Command::AttackMove(mine, Vector2{ 700.0f, 0.0f }));
        RunTicks(world, 20 * 15);
        CHECK((Resolve(world, enemy) == nullptr) == (pass == 1));
        CHECK(Dist(world.units[0].position, Vector2{ 700.0f, 0.0f }) <= WAYPOINT_RADIUS + 1.0f);
    }
}

TEST(Patrol_BouncesBetweenStartAndClickedPoint)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    const auto mine = std::vector<UnitHandle>{ HandleOf(world, 0) };
    EnqueueCommand(world, Command::Patrol(mine, Vector2{ 300.0f, 0.0f }));

    bool reachedB = false, returnedToA = false;
    for (int i = 0; i < 20 * 40 && !returnedToA; ++i)
    {
        SimulateTick(world, FIXED_DT);
        CHECK(world.units[0].order == UnitOrder::Patrol); // 끝까지 순찰을 유지한다 (Move처럼 끝나지 않음)
        if (Dist(world.units[0].position, Vector2{ 300.0f, 0.0f }) <= WAYPOINT_RADIUS + 1.0f) reachedB = true;
        if (reachedB && Dist(world.units[0].position, Vector2{ 0.0f, 0.0f }) <= WAYPOINT_RADIUS + 1.0f)
            returnedToA = true;
    }
    CHECK(reachedB);
    CHECK(returnedToA);
}

TEST(Combat_PatrolEngagesEnemyOnRouteThenResumes)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    const UnitHandle enemy = SpawnUnit(world, Vector2{ 300.0f, 90.0f }, UnitKind::Worker, TEAM_ENEMY);
    const auto mine = std::vector<UnitHandle>{ HandleOf(world, 0) };
    EnqueueCommand(world, Command::Patrol(mine, Vector2{ 700.0f, 0.0f }));
    RunTicks(world, 20 * 15);
    CHECK(Resolve(world, enemy) == nullptr);       // 순찰하다 만난 적을 처치하고
    CHECK(world.units[0].order == UnitOrder::Patrol); // 명령이 Attack/Idle로 안 바뀌고 순찰을 유지한다
}

TEST(Command_CannotControlOtherTeam)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    const UnitHandle enemy = SpawnUnit(world, Vector2{ 1000.0f, 0.0f }, UnitKind::Soldier, TEAM_ENEMY);
    Command move = Command::Move({ enemy }, Vector2{ 500.0f, 0.0f });
    move.team = TEAM_PLAYER;
    EnqueueCommand(world, move);
    RunTicks(world, 5);
    CHECK_NEAR(Resolve(world, enemy)->position.x, 1000.0f, 1e-4);
}

TEST(Combat_TenVersusTenEndsAndIsDeterministic)
{
    auto run = []() {
        World world = CreateSandbox();
        std::vector<UnitHandle> left, right;
        for (std::uint32_t i = 0; i < world.units.size(); ++i)
            (world.units[i].team == TEAM_PLAYER ? left : right).push_back(HandleOf(world, i));
        EnqueueCommand(world, Command::AttackMove(left, Vector2{ 300.0f, 0.0f }));
        EnqueueCommand(world, Command::AttackMove(right, Vector2{ -300.0f, 0.0f }));
        RunTicks(world, 20 * 60);
        return world;
    };
    const World a = run();
    const World b = run();
    CHECK(CountKind(a, UnitKind::Soldier, TEAM_PLAYER) == 0 || CountKind(a, UnitKind::Soldier, TEAM_ENEMY) == 0);
    CHECK(a.units.size() == b.units.size());
    for (size_t i = 0; i < a.units.size(); ++i)
    {
        CHECK(a.units[i].alive == b.units[i].alive);
        CHECK(a.units[i].hp == b.units[i].hp);
        CHECK(std::memcmp(&a.units[i].position, &b.units[i].position, sizeof(Vector2)) == 0);
    }
}

// ---------------------------------------------------------------------------
// 단계 4: 경제 / 생산
// ---------------------------------------------------------------------------
TEST(Economy_WorkerGathersAndDeposits)
{
    World world = Field(30, 12);
    SpawnStructure(world, UnitKind::Base, TEAM_PLAYER, 2, 4);
    const UnitHandle mine = SpawnStructure(world, UnitKind::Mine, TEAM_NEUTRAL, 9, 4);
    const UnitHandle worker = SpawnUnit(world, At(world.map, 7, 5), UnitKind::Worker);
    EnqueueCommand(world, Command::Gather({ worker }, mine));

    RunTicks(world, 20 * 20);
    CHECK(world.minerals[TEAM_PLAYER] >= GetRules().carryAmount * 3);
    CHECK(world.minerals[TEAM_PLAYER] % GetRules().carryAmount == 0);
    // 광산에서 빠진 양 = 반납한 양 + 들고 있는 양
    CHECK(GetRules().mineAmount - Resolve(world, mine)->resources ==
          world.minerals[TEAM_PLAYER] + Resolve(world, worker)->carrying);
}

TEST(Economy_TrainTakesBuildTimeAndCost)
{
    World world = Field(20, 20);
    const UnitHandle base = SpawnStructure(world, UnitKind::Base, TEAM_PLAYER, 8, 8);
    world.minerals[TEAM_PLAYER] = 120;
    EnqueueCommand(world, Command::Train(base, UnitKind::Worker));

    RunTicks(world, StatsOf(UnitKind::Worker).buildTicks - 1);
    CHECK(world.minerals[TEAM_PLAYER] == 70);
    CHECK(CountKind(world, UnitKind::Worker, TEAM_PLAYER) == 0);
    SimulateTick(world, FIXED_DT);
    CHECK(CountKind(world, UnitKind::Worker, TEAM_PLAYER) == 1);
}

TEST(Economy_NoMineralsOrSupplyBlocksTraining)
{
    World world = Field(30, 20);
    const UnitHandle base = SpawnStructure(world, UnitKind::Base, TEAM_PLAYER, 8, 8);
    world.minerals[TEAM_PLAYER] = StatsOf(UnitKind::Worker).cost - 1;
    EnqueueCommand(world, Command::Train(base, UnitKind::Worker));
    SimulateTick(world, FIXED_DT);
    CHECK(Resolve(world, base)->queue.empty());

    world.minerals[TEAM_PLAYER] = 1000;
    const int cap = StatsOf(UnitKind::Base).supplyProvided;
    for (int i = 0; i < cap - 1; ++i) SpawnUnit(world, At(world.map, 1 + i, 2), UnitKind::Worker);
    EnqueueCommand(world, Command::Train(base, UnitKind::Worker));
    EnqueueCommand(world, Command::Train(base, UnitKind::Worker)); // 대기열도 인구를 차지한다
    SimulateTick(world, FIXED_DT);
    CHECK(Resolve(world, base)->queue.size() == 1);
    CHECK(SupplyUsed(world, TEAM_PLAYER) == cap);
}

TEST(Economy_BuildBlocksTilesAndCompletes)
{
    World world = Field(30, 12);
    const UnitHandle worker = SpawnUnit(world, At(world.map, 3, 5), UnitKind::Worker);
    world.minerals[TEAM_PLAYER] = 200;
    const Vector2 site{ world.map.origin.x + 11.0f * TILE_SIZE, world.map.origin.y + 6.0f * TILE_SIZE };
    EnqueueCommand(world, Command::Build({ worker }, UnitKind::Depot, site));
    SimulateTick(world, FIXED_DT);
    CHECK(world.minerals[TEAM_PLAYER] == 100);
    CHECK(!world.map.Passable(10, 5) && !world.map.Passable(11, 6));
    CHECK(BuildError(world, TEAM_PLAYER, UnitKind::Depot, site) != nullptr);
    CHECK(SupplyCap(world, TEAM_PLAYER) == 0); // 공사 중에는 인구를 주지 않는다

    RunTicks(world, StatsOf(UnitKind::Depot).buildTicks + 20 * 5);
    CHECK(CountKind(world, UnitKind::Depot, TEAM_PLAYER) == 1);
    CHECK(SupplyCap(world, TEAM_PLAYER) == StatsOf(UnitKind::Depot).supplyProvided);
}

TEST(Economy_BuilderReturnsToMining)
{
    World world = Field(30, 12);
    SpawnStructure(world, UnitKind::Base, TEAM_PLAYER, 2, 4);
    SpawnStructure(world, UnitKind::Mine, TEAM_NEUTRAL, 9, 4);
    const UnitHandle worker = SpawnUnit(world, At(world.map, 7, 5), UnitKind::Worker);
    world.minerals[TEAM_PLAYER] = 100;
    const Vector2 site{ world.map.origin.x + 15.0f * TILE_SIZE, world.map.origin.y + 6.0f * TILE_SIZE };
    EnqueueCommand(world, Command::Build({ worker }, UnitKind::Depot, site));
    RunTicks(world, StatsOf(UnitKind::Depot).buildTicks + 20 * 20);
    CHECK(Resolve(world, worker)->order == UnitOrder::Gather);
    CHECK(world.minerals[TEAM_PLAYER] > 0);
}

TEST(Economy_BuildingChangesPathsOfMovingUnits)
{
    World world = Field(30, 12);
    const UnitHandle walker = SpawnUnit(world, At(world.map, 2, 6));
    EnqueueCommand(world, Command::Move({ walker }, At(world.map, 25, 6)));
    RunTicks(world, 10);
    SpawnStructure(world, UnitKind::Barracks, TEAM_PLAYER, 12, 5); // 가는 길을 막는다
    RunTicks(world, 20 * 15);
    CHECK(Dist(Resolve(world, walker)->position, At(world.map, 25, 6)) <= 4.0f);
}

TEST(Economy_RallyPointReceivesNewUnit)
{
    World world = Field(30, 12);
    const UnitHandle base = SpawnStructure(world, UnitKind::Base, TEAM_PLAYER, 2, 4);
    const UnitHandle mine = SpawnStructure(world, UnitKind::Mine, TEAM_NEUTRAL, 9, 4);
    world.minerals[TEAM_PLAYER] = 50;
    EnqueueCommand(world, Command::Rally({ base }, Resolve(world, mine)->position));
    EnqueueCommand(world, Command::Train(base, UnitKind::Worker));
    RunTicks(world, StatsOf(UnitKind::Worker).buildTicks + 20 * 20);
    CHECK(world.minerals[TEAM_PLAYER] > 0); // 집결 지점이 광산이면 채집을 시작한다
}

// ---------------------------------------------------------------------------
// 단계 5: 승패 / AI
// ---------------------------------------------------------------------------
TEST(Victory_WhenEnemyBaseDestroyed)
{
    World world = Field(30, 12);
    world.matchActive = true;
    SpawnStructure(world, UnitKind::Base, TEAM_PLAYER, 2, 4);
    const UnitHandle enemy = SpawnStructure(world, UnitKind::Base, TEAM_ENEMY, 20, 4);
    SimulateTick(world, FIXED_DT);
    CHECK(world.winner == 0);
    RemoveUnit(world, enemy);
    SimulateTick(world, FIXED_DT);
    CHECK(world.winner == TEAM_PLAYER);
}

TEST(Map_DefaultIsConnected)
{
    const World world = CreateMatch(DefaultMap());
    Vector2 bases[3]{};
    for (const Unit& u : world.units)
        if (u.alive && u.kind == UnitKind::Base) bases[u.team] = XY(u.position);
    for (const Unit& u : world.units)
    {
        if (!u.alive || u.kind != UnitKind::Mine) continue;
        // 광산 바로 아래 칸까지 양 팀 본진에서 갈 수 있어야 한다
        const Vector2 below = NearestPassable(world.map, Vector2{ u.position.x, u.position.y + TILE_SIZE * 1.5f },
                                              UNIT_RADIUS);
        for (int team = 1; team <= 2; ++team)
            CHECK(FindPath(world.map, bases[team], below, UNIT_RADIUS).reached);
    }
}

TEST(Ai_FieldsADroneCarrier)
{
    // 모함을 띄우고 격납고를 채우는 데까지 간다 (공군 전체가 실제로 돌아가는지 확인)
    World   world = CreateMatch(DefaultMap());
    AiState ai(TEAM_ENEMY, 99u);
    const std::uint64_t limit = 20 * 60 * 30; // 30분
    bool    carrier = false, launched = false;
    while (world.tick < limit && !launched)
    {
        UpdateAi(world, ai);
        SimulateTick(world, FIXED_DT);
        for (const Unit& u : world.units)
        {
            if (!u.alive || u.team != TEAM_ENEMY) continue;
            if (u.kind == UnitKind::Carrier)
            {
                carrier = true;
                CHECK(DroneTotal(world, u) <= CARRIER_DRONES_MAX); // 한도를 넘겨 뽑지 않는다
            }
            if (u.kind == UnitKind::Drone) launched = true;
        }
    }
    CHECK(carrier);
    CHECK(launched); // 적과 만나면 드론을 실제로 내보낸다
}

TEST(Ai_BuildsAirfieldAndFliesFighters)
{
    // AI가 공군을 실제로 쓰는지. 쓰지 않으면 공중전 기능이 한쪽만 가진 것이 된다.
    World   world = CreateMatch(DefaultMap());
    AiState ai(TEAM_ENEMY, 99u);
    const std::uint64_t limit = 20 * 60 * 20; // 20분
    bool    airfield = false, fighter = false;
    while (world.tick < limit && !fighter)
    {
        UpdateAi(world, ai);
        SimulateTick(world, FIXED_DT);
        for (const Unit& u : world.units)
        {
            if (!u.alive || u.team != TEAM_ENEMY) continue;
            if (u.kind == UnitKind::Airfield && u.complete) airfield = true;
            if (u.kind == UnitKind::Fighter)
            {
                fighter = true;
                CHECK_NEAR(u.position.z, world.map.HeightAt(XY(u.position)) + FLIGHT_HEIGHT, 1e-3);
            }
        }
    }
    CHECK(airfield);
    CHECK(fighter);
}

TEST(Ai_VersusAiFinishesWithSameWinner)
{
    auto run = [](std::uint64_t& ticks) {
        World world = CreateMatch(DefaultMap());
        AiState a(TEAM_PLAYER, 7u);
        AiState b(TEAM_ENEMY, 1234u);
        const std::uint64_t limit = 20 * 60 * 40; // 40분
        while (world.winner == 0 && world.tick < limit)
        {
            UpdateAi(world, a);
            UpdateAi(world, b);
            SimulateTick(world, FIXED_DT);
        }
        ticks = world.tick;
        return world.winner;
    };

    std::uint64_t ticksA = 0, ticksB = 0;
    const int first  = run(ticksA);
    const int second = run(ticksB);
    std::printf("    AI vs AI: winner %d after %.1f min (game time)\n", first, ticksA * FIXED_DT / 60.0);
    CHECK(first == TEAM_PLAYER || first == TEAM_ENEMY);
    CHECK(first == second);
    CHECK(ticksA == ticksB);
}
