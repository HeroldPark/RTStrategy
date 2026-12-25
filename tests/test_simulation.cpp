// ============================================================================
//  test_simulation.cpp - rts_core(시뮬레이션) 단위 테스트
//  창을 열지 않는다. 실행: ctest --test-dir build  또는  ./build/rts_tests [이름 필터]
// ============================================================================
#include "test_framework.h"

#include "core/simulation.h"

#include <algorithm>
#include <cstring>
#include <vector>

using namespace rts;

#include "test_helpers.h"

// ---------------------------------------------------------------------------
// 초기 배치
// ---------------------------------------------------------------------------
TEST(InitialUnits_CountIdsAndNoOverlap)
{
    const World world = CreateInitialWorld();
    CHECK(static_cast<int>(world.units.size()) == INITIAL_UNIT_COUNT);
    CHECK(AliveCount(world) == INITIAL_UNIT_COUNT);

    for (size_t i = 0; i < world.units.size(); ++i)
    {
        CHECK(world.units[i].id == static_cast<std::uint32_t>(i + 1));
        CHECK(world.units[i].order == UnitOrder::Idle);
    }
    CHECK(NoBodyOverlap(world));
}

TEST(InitialUnits_StayStillWithoutCommands)
{
    World world = CreateInitialWorld();
    const std::vector<Unit> before = world.units;
    RunTicks(world, 100);
    CHECK(world.tick == 100);

    for (size_t i = 0; i < before.size(); ++i)
    {
        CHECK_NEAR(world.units[i].position.x, before[i].position.x, 1e-4);
        CHECK_NEAR(world.units[i].position.y, before[i].position.y, 1e-4);
    }
}

// ---------------------------------------------------------------------------
// 이동 / 도착
// ---------------------------------------------------------------------------
TEST(Move_ReachesTargetAndStops)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    Unit& u = world.units[0];
    SetTarget(u, 300.0f, 400.0f); // 거리 500 -> 160/s로 약 3.1초 = 63틱

    RunTicks(world, 70);
    CHECK(Dist(u.position, u.target) <= ARRIVE_RADIUS);
    CHECK(u.order == UnitOrder::Move); // 도착 후에도 유지 (밀려나면 복귀)

    const Vector3 arrived = u.position;
    RunTicks(world, 20);
    CHECK_NEAR(u.position.x, arrived.x, 1e-4);
    CHECK_NEAR(u.position.y, arrived.y, 1e-4);
}

TEST(Move_SpeedPerTickIsUnitSpeed)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    SetTarget(world.units[0], 1000.0f, 0.0f);

    SimulateTick(world, FIXED_DT);
    CHECK_NEAR(world.units[0].position.x, UNIT_SPEED * FIXED_DT, 1e-4);
    CHECK_NEAR(world.units[0].position.y, 0.0f, 1e-6);
}

TEST(Move_DoesNotOvershootTarget)
{
    // 한 틱 이동량(8)보다 가까운 목표: 정확히 목표에 멈춘다
    World world = MakeWorld({ { 0.0f, 0.0f } });
    SetTarget(world.units[0], 5.0f, 0.0f);

    SimulateTick(world, FIXED_DT);
    CHECK_NEAR(world.units[0].position.x, 5.0f, 1e-4);
}

TEST(Tick_SavesPreviousPositionBeforeMoving)
{
    // 렌더 보간 계약: 틱이 끝나면 previousPosition = 이동 전 위치
    World world = MakeWorld({ { 10.0f, 20.0f } });
    Unit& u = world.units[0];
    SetTarget(u, 500.0f, 20.0f);

    SimulateTick(world, FIXED_DT);
    CHECK_NEAR(u.previousPosition.x, 10.0f, 1e-6);
    CHECK_NEAR(u.previousPosition.y, 20.0f, 1e-6);
    CHECK(u.position.x > u.previousPosition.x);

    // 두 번째 틱: previousPosition이 "첫 틱 이후 위치"로 갱신돼야 한다
    // (첫 틱만 보면 초기값과 같아서 저장 누락을 잡지 못한다)
    const Vector3 afterFirst = u.position;
    SimulateTick(world, FIXED_DT);
    CHECK_NEAR(u.previousPosition.x, afterFirst.x, 1e-6);
    CHECK_NEAR(u.previousPosition.y, afterFirst.y, 1e-6);

    const Vector3 mid = RenderPositionOf(u, 0.5f);
    CHECK_NEAR(mid.x, (u.previousPosition.x + u.position.x) * 0.5f, 1e-4);
}

// ---------------------------------------------------------------------------
// Separation steering / 격자 이웃 검색
// ---------------------------------------------------------------------------
TEST(Separation_PushesOverlappingUnitsApart)
{
    World world = MakeWorld({ { 0.0f, 0.0f }, { 10.0f, 0.0f } });
    float prev = Dist(world.units[0].position, world.units[1].position);

    for (int t = 0; t < 40; ++t)
    {
        SimulateTick(world, FIXED_DT);
        const float d = Dist(world.units[0].position, world.units[1].position);
        CHECK(d >= prev - 1e-4f); // 거리가 줄어들지 않는다
        prev = d;
    }
    CHECK(NoBodyOverlap(world));
    // 대칭으로 밀려난다 (질량중심 유지)
    CHECK_NEAR(world.units[0].position.x + world.units[1].position.x, 10.0f, 1e-3);
}

TEST(Separation_HandlesIdenticalPositions)
{
    // 완전히 같은 좌표: 0으로 나누기 없이(NaN 없이) 분리돼야 한다
    World world = MakeWorld({ { 50.0f, 50.0f }, { 50.0f, 50.0f } });
    RunTicks(world, 60);

    for (const Unit& u : world.units)
    {
        CHECK(std::isfinite(u.position.x));
        CHECK(std::isfinite(u.position.y));
    }
    CHECK(NoBodyOverlap(world));
}

TEST(Speed_IsClampedToUnitMaxSpeed)
{
    // 한 점에 많이 겹쳐 놓아 separation이 크게 더해져도 틱당 이동량은 UNIT_MAX_SPEED*dt 이하
    World world;
    for (int i = 0; i < 6; ++i)
    {
        SpawnUnit(world, Vector2{ static_cast<float>(i) * 0.5f, 0.0f });
        SetTarget(world.units.back(), 1000.0f, 0.0f);
    }

    for (int t = 0; t < 20; ++t)
    {
        SimulateTick(world, FIXED_DT);
        for (const Unit& u : world.units)
        {
            CHECK(Dist(u.position, u.previousPosition) <= UNIT_MAX_SPEED * FIXED_DT + 1e-3f);
        }
    }
}

TEST(SpatialGrid_FindsEveryClosePair)
{
    // 음수 좌표를 포함해 흩뿌린 300기: 격자가 모든 근접 쌍을 중복 없이 찾아야 한다 (전수 검사와 비교)
    const float cell = UNIT_RADIUS * 2.0f + SEPARATION_MARGIN;
    World world;
    // 고정 시드 LCG: 규칙적인 배치는 이웃 방향이 한쪽으로 치우쳐 누락을 못 잡는다
    std::uint32_t seed = 12345u;
    auto next = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>((seed >> 16) % 600u) - 300.0f;
    };
    for (int i = 0; i < 300; ++i)
    {
        const float x = next();
        const float y = next();
        SpawnUnit(world, Vector2{ x, y });
    }
    RemoveUnit(world, HandleOf(world, 7));

    SpatialGrid grid;
    grid.Build(world.units, cell);

    int closePairs = 0;
    std::vector<int> found;
    for (int i = 0; i < 300; ++i)
    {
        if (!world.units[i].alive) continue;
        grid.Query(i, found);
        for (size_t k = 1; k < found.size(); ++k) CHECK(found[k - 1] < found[k]);
        for (int j : found) CHECK(j > i && world.units[j].alive);

        for (int j = i + 1; j < 300; ++j)
        {
            if (!world.units[j].alive) continue;
            if (Dist(world.units[i].position, world.units[j].position) >= cell) continue;
            ++closePairs;
            CHECK(std::binary_search(found.begin(), found.end(), j));
        }
    }
    CHECK(closePairs > 50); // 검사할 쌍이 실제로 있었는지
}

// ---------------------------------------------------------------------------
// 명령 큐
// ---------------------------------------------------------------------------
TEST(Command_AppliedOnlyAtItsTick)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    Command move = Command::Move(AliveUnits(world), Vector2{ 500.0f, 0.0f });
    move.tick = 3;
    EnqueueCommand(world, move);
    CHECK(world.units[0].order == UnitOrder::Idle); // 넣는 것만으로는 바뀌지 않는다

    RunTicks(world, 3); // 틱 0, 1, 2
    CHECK_NEAR(world.units[0].position.x, 0.0f, 1e-6);
    SimulateTick(world, FIXED_DT); // 틱 3
    CHECK_NEAR(world.units[0].position.x, UNIT_SPEED * FIXED_DT, 1e-4);
    CHECK(world.pending.empty());
}

TEST(Command_PastTickIsClampedToCurrent)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    RunTicks(world, 5);
    EnqueueCommand(world, Command::Move(AliveUnits(world), Vector2{ 500.0f, 0.0f }));
    CHECK(world.pending[0].tick == 5);
}

TEST(MoveCommand_OnlyListedUnitsGetTargets)
{
    World world = CreateInitialWorld();
    EnqueueCommand(world, Command::Move({ HandleOf(world, 1), HandleOf(world, 5) },
                                        Vector2{ 200.0f, -50.0f }));
    SimulateTick(world, FIXED_DT);
    for (size_t i = 0; i < world.units.size(); ++i)
    {
        CHECK((world.units[i].order == UnitOrder::Move) == (i == 1 || i == 5));
    }
}

TEST(MoveCommand_FormationCenteredAndSpaced)
{
    World world = CreateInitialWorld();
    const Vector2 click{ 300.0f, 200.0f };
    EnqueueCommand(world, Command::Move(AliveUnits(world), click));
    SimulateTick(world, FIXED_DT);

    // 8기 -> 3열 3행 격자: 행/열 중심이 클릭 지점, 슬롯 간 최소 간격 = FORMATION_SPACING
    const std::vector<Unit>& units = world.units;
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (const Unit& u : units)
    {
        minX = std::fmin(minX, u.target.x); maxX = std::fmax(maxX, u.target.x);
        minY = std::fmin(minY, u.target.y); maxY = std::fmax(maxY, u.target.y);
    }
    CHECK_NEAR((minX + maxX) * 0.5f, click.x, 1e-3);
    CHECK_NEAR((minY + maxY) * 0.5f, click.y, 1e-3);

    for (size_t i = 0; i < units.size(); ++i)
        for (size_t j = i + 1; j < units.size(); ++j)
            CHECK(Dist(units[i].target, units[j].target) >= FORMATION_SPACING - 1e-3f);
}

TEST(MoveCommand_GroupArrivesWithoutOverlap)
{
    World world = CreateInitialWorld();
    EnqueueCommand(world, Command::Move(AliveUnits(world), Vector2{ 600.0f, -400.0f }));

    RunTicks(world, 20 * 10); // 10초
    for (const Unit& u : world.units) CHECK(Dist(u.position, u.target) <= 2.0f);
    CHECK(NoBodyOverlap(world));
}

// ---------------------------------------------------------------------------
// 경유지
// ---------------------------------------------------------------------------
TEST(Waypoints_VisitedInOrder)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    const auto all = AliveUnits(world);
    const Vector2 a{ 200.0f, 0.0f }, b{ 200.0f, 200.0f }, c{ 0.0f, 200.0f };
    EnqueueCommand(world, Command::Move(all, a));
    EnqueueCommand(world, Command::Move(all, b, true));
    EnqueueCommand(world, Command::Move(all, c, true));

    float closestA = 1e9f, closestB = 1e9f;
    int tickA = 0, tickB = 0;
    for (int t = 0; t < 200; ++t)
    {
        SimulateTick(world, FIXED_DT);
        const float da = Dist(world.units[0].position, a);
        const float db = Dist(world.units[0].position, b);
        if (da < closestA) { closestA = da; tickA = t; }
        if (db < closestB) { closestB = db; tickB = t; }
    }
    CHECK(closestA <= WAYPOINT_RADIUS);
    CHECK(closestB <= WAYPOINT_RADIUS);
    CHECK(tickA < tickB);
    CHECK(Dist(world.units[0].position, c) <= ARRIVE_RADIUS);
    CHECK(world.units[0].waypoints.empty());
}

TEST(Waypoints_PlainMoveReplacesQueue)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    const auto all = AliveUnits(world);
    EnqueueCommand(world, Command::Move(all, Vector2{ 200.0f, 0.0f }));
    EnqueueCommand(world, Command::Move(all, Vector2{ 200.0f, 200.0f }, true));
    SimulateTick(world, FIXED_DT);
    CHECK(world.units[0].waypoints.size() == 1);

    EnqueueCommand(world, Command::Move(all, Vector2{ -300.0f, 0.0f }));
    SimulateTick(world, FIXED_DT);
    CHECK(world.units[0].waypoints.empty());
    CHECK_NEAR(world.units[0].target.x, -300.0f, 1e-4);
}

TEST(Waypoints_QueuedMoveOnIdleUnitStartsNow)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    EnqueueCommand(world, Command::Move(AliveUnits(world), Vector2{ 500.0f, 0.0f }, true));
    SimulateTick(world, FIXED_DT);
    CHECK(world.units[0].order == UnitOrder::Move);
    CHECK(world.units[0].position.x > 0.0f);
}

// ---------------------------------------------------------------------------
// 정지 / 위치 고수
// ---------------------------------------------------------------------------
TEST(Stop_HaltsAndClearsWaypoints)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    const auto all = AliveUnits(world);
    EnqueueCommand(world, Command::Move(all, Vector2{ 500.0f, 0.0f }));
    EnqueueCommand(world, Command::Move(all, Vector2{ 500.0f, 500.0f }, true));
    RunTicks(world, 5);

    EnqueueCommand(world, Command::Stop(all));
    const float x = world.units[0].position.x;
    RunTicks(world, 20);
    CHECK_NEAR(world.units[0].position.x, x, 1e-4);
    CHECK(world.units[0].order == UnitOrder::Idle);
    CHECK(world.units[0].waypoints.empty());
}

TEST(Hold_IsNotPushedButStopIs)
{
    World world = MakeWorld({ { 0.0f, 0.0f }, { 10.0f, 0.0f } });
    EnqueueCommand(world, Command::Hold({ HandleOf(world, 0) }));
    RunTicks(world, 60);

    CHECK_NEAR(world.units[0].position.x, 0.0f, 1e-6); // 고수: 그대로
    CHECK(world.units[1].position.x > 10.0f);          // 상대만 밀려난다
    CHECK(NoBodyOverlap(world));

    // 정지로 바꾸면 다시 밀린다
    SpawnUnit(world, Vector2{ -5.0f, 0.0f });
    EnqueueCommand(world, Command::Stop({ HandleOf(world, 0) }));
    RunTicks(world, 20);
    CHECK(world.units[0].position.x > 0.0f);
}

// ---------------------------------------------------------------------------
// 핸들 / 생성 / 제거
// ---------------------------------------------------------------------------
TEST(Handle_InvalidAfterRemoveAndSlotReuse)
{
    World world = MakeWorld({ { 0.0f, 0.0f }, { 100.0f, 0.0f } });
    const UnitHandle old = HandleOf(world, 0);
    CHECK(Resolve(world, old) != nullptr);
    CHECK(Resolve(world, UnitHandle{}) == nullptr);
    CHECK(Resolve(world, UnitHandle{ 99, 1 }) == nullptr);

    CHECK(RemoveUnit(world, old));
    CHECK(Resolve(world, old) == nullptr);
    CHECK(!RemoveUnit(world, old));
    CHECK(AliveCount(world) == 1);

    const UnitHandle fresh = SpawnUnit(world, Vector2{ 50.0f, 50.0f });
    CHECK(fresh.index == old.index); // 슬롯 재사용
    CHECK(world.units.size() == 2);
    CHECK(Resolve(world, old) == nullptr); // 옛 핸들은 여전히 무효
    CHECK(Resolve(world, fresh) != nullptr);
    CHECK(Resolve(world, fresh)->id == 3);
}

TEST(Command_StaleHandleDoesNotAffectReusedSlot)
{
    World world = MakeWorld({ { 0.0f, 0.0f } });
    const UnitHandle old = HandleOf(world, 0);
    EnqueueCommand(world, Command::Remove({ old }));
    EnqueueCommand(world, Command::Spawn(Vector2{ 0.0f, 0.0f }, 1));
    EnqueueCommand(world, Command::Move({ old }, Vector2{ 500.0f, 0.0f }));
    SimulateTick(world, FIXED_DT);

    CHECK(AliveCount(world) == 1);
    CHECK(world.units[0].order == UnitOrder::Idle);
}

TEST(Remove_DeadUnitDoesNotPushOthers)
{
    World world = MakeWorld({ { 0.0f, 0.0f }, { 10.0f, 0.0f } });
    EnqueueCommand(world, Command::Remove({ HandleOf(world, 0) }));
    RunTicks(world, 10);
    CHECK_NEAR(world.units[1].position.x, 10.0f, 1e-6);
}

TEST(Spawn_CreatesSeparatedUnits)
{
    World world;
    EnqueueCommand(world, Command::Spawn(Vector2{ 100.0f, 100.0f }, 500));
    SimulateTick(world, FIXED_DT);
    CHECK(AliveCount(world) == 500);
    CHECK(NoBodyOverlap(world));
}

// ---------------------------------------------------------------------------
// 결정론: 같은 초기 상태 + 같은 명령 목록 -> 비트 단위로 같은 결과 (리플레이의 기초)
// ---------------------------------------------------------------------------
TEST(Determinism_SameCommandListSameResult)
{
    std::vector<Command> script;
    {
        const World initial = CreateInitialWorld();
        const std::vector<UnitHandle> all = AliveUnits(initial);
        std::vector<UnitHandle> even, odd;
        for (size_t i = 0; i < all.size(); ++i) (i % 2 == 0 ? even : odd).push_back(all[i]);

        auto at = [&script](std::uint64_t tick, Command c) { c.tick = tick; script.push_back(c); };
        at(0,   Command::Move(even, Vector2{ -250.0f, 180.0f }));
        at(10,  Command::Spawn(Vector2{ -100.0f, 80.0f }, 20));
        at(50,  Command::Move(odd, Vector2{ 40.0f, 40.0f })); // 두 그룹이 교차하게
        at(60,  Command::Move(odd, Vector2{ -200.0f, 100.0f }, true));
        at(70,  Command::Hold({ even[0] }));
        at(80,  Command::Remove({ even[1] }));
        at(90,  Command::Spawn(Vector2{ 0.0f, 0.0f }, 3));
        at(120, Command::Stop(odd));
    }

    // upFront: 명령 목록을 처음에 모두 넣는다 (리플레이 재생)
    // 아니면: 해당 틱 직전에 하나씩 넣는다 (실제 플레이)
    auto run = [&script](bool upFront) {
        World world = CreateInitialWorld();
        if (upFront)
            for (const Command& c : script) EnqueueCommand(world, c);
        for (int t = 0; t < 200; ++t)
        {
            if (!upFront)
                for (const Command& c : script)
                    if (c.tick == world.tick) EnqueueCommand(world, c);
            SimulateTick(world, FIXED_DT);
        }
        return world;
    };

    const World a = run(true);
    const World b = run(false);
    CHECK(a.units.size() == b.units.size());
    for (size_t i = 0; i < a.units.size() && i < b.units.size(); ++i)
    {
        CHECK(a.units[i].alive == b.units[i].alive);
        CHECK(a.units[i].generation == b.units[i].generation);
        CHECK(std::memcmp(&a.units[i].position, &b.units[i].position, sizeof(Vector2)) == 0);
        CHECK(std::memcmp(&a.units[i].previousPosition, &b.units[i].previousPosition, sizeof(Vector2)) == 0);
    }
}

int main(int argc, char** argv)
{
    return rts_test::RunAll(argc, argv);
}
