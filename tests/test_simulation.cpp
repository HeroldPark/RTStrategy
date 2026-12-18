// ============================================================================
//  test_simulation.cpp - rts_core(시뮬레이션) 단위 테스트
//  창을 열지 않는다. 실행: ctest --test-dir build  또는  ./build/rts_tests [이름 필터]
// ============================================================================
#include "test_framework.h"

#include "core/simulation.h"

#include <cstring>
#include <vector>

using namespace rts;

namespace
{

float Dist(Vector2 a, Vector2 b)
{
    return std::sqrt(LengthSq(Vec2Sub(a, b)));
}

Unit MakeUnit(float x, float y)
{
    Unit u;
    u.position         = Vector2{ x, y };
    u.previousPosition = u.position;
    u.target           = u.position;
    return u;
}

void RunTicks(std::vector<Unit>& units, int ticks)
{
    for (int i = 0; i < ticks; ++i) SimulateTick(units, FIXED_DT);
}

// 모든 쌍이 서로 몸체(radius 합)만큼은 떨어져 있는지
bool NoBodyOverlap(const std::vector<Unit>& units)
{
    for (size_t i = 0; i < units.size(); ++i)
        for (size_t j = i + 1; j < units.size(); ++j)
            if (Dist(units[i].position, units[j].position) < units[i].radius + units[j].radius)
                return false;
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// 초기 배치
// ---------------------------------------------------------------------------
TEST(InitialUnits_CountIdsAndNoOverlap)
{
    const std::vector<Unit> units = CreateInitialUnits();
    CHECK(static_cast<int>(units.size()) == INITIAL_UNIT_COUNT);

    for (size_t i = 0; i < units.size(); ++i)
    {
        CHECK(units[i].id == static_cast<std::uint32_t>(i + 1));
        CHECK(!units[i].hasTarget);
        CHECK(!units[i].selected);
    }
    CHECK(NoBodyOverlap(units));
}

TEST(InitialUnits_StayStillWithoutCommands)
{
    std::vector<Unit> units = CreateInitialUnits();
    const std::vector<Unit> before = units;
    RunTicks(units, 100);

    for (size_t i = 0; i < units.size(); ++i)
    {
        CHECK_NEAR(units[i].position.x, before[i].position.x, 1e-4);
        CHECK_NEAR(units[i].position.y, before[i].position.y, 1e-4);
    }
}

// ---------------------------------------------------------------------------
// 이동 / 도착
// ---------------------------------------------------------------------------
TEST(Move_ReachesTargetAndStops)
{
    std::vector<Unit> units{ MakeUnit(0.0f, 0.0f) };
    units[0].target    = Vector2{ 300.0f, 400.0f }; // 거리 500 -> 160/s로 약 3.1초 = 63틱
    units[0].hasTarget = true;

    RunTicks(units, 70);
    CHECK(Dist(units[0].position, units[0].target) <= ARRIVE_RADIUS);
    CHECK(units[0].hasTarget); // 도착 후에도 목표 유지 (밀려나면 복귀)

    const Vector2 arrived = units[0].position;
    RunTicks(units, 20);
    CHECK_NEAR(units[0].position.x, arrived.x, 1e-4);
    CHECK_NEAR(units[0].position.y, arrived.y, 1e-4);
}

TEST(Move_SpeedPerTickIsUnitSpeed)
{
    std::vector<Unit> units{ MakeUnit(0.0f, 0.0f) };
    units[0].target    = Vector2{ 1000.0f, 0.0f };
    units[0].hasTarget = true;

    SimulateTick(units, FIXED_DT);
    CHECK_NEAR(units[0].position.x, UNIT_SPEED * FIXED_DT, 1e-4);
    CHECK_NEAR(units[0].position.y, 0.0f, 1e-6);
}

TEST(Move_DoesNotOvershootTarget)
{
    // 한 틱 이동량(8)보다 가까운 목표: 정확히 목표에 멈춘다
    std::vector<Unit> units{ MakeUnit(0.0f, 0.0f) };
    units[0].target    = Vector2{ 5.0f, 0.0f };
    units[0].hasTarget = true;

    SimulateTick(units, FIXED_DT);
    CHECK_NEAR(units[0].position.x, 5.0f, 1e-4);
}

TEST(Tick_SavesPreviousPositionBeforeMoving)
{
    // 렌더 보간 계약: 틱이 끝나면 previousPosition = 이동 전 위치
    std::vector<Unit> units{ MakeUnit(10.0f, 20.0f) };
    units[0].target    = Vector2{ 500.0f, 20.0f };
    units[0].hasTarget = true;

    SimulateTick(units, FIXED_DT);
    CHECK_NEAR(units[0].previousPosition.x, 10.0f, 1e-6);
    CHECK_NEAR(units[0].previousPosition.y, 20.0f, 1e-6);
    CHECK(units[0].position.x > units[0].previousPosition.x);

    // 두 번째 틱: previousPosition이 "첫 틱 이후 위치"로 갱신돼야 한다
    // (첫 틱만 보면 초기값과 같아서 저장 누락을 잡지 못한다)
    const Vector2 afterFirst = units[0].position;
    SimulateTick(units, FIXED_DT);
    CHECK_NEAR(units[0].previousPosition.x, afterFirst.x, 1e-6);
    CHECK_NEAR(units[0].previousPosition.y, afterFirst.y, 1e-6);

    const Vector2 mid = RenderPositionOf(units[0], 0.5f);
    CHECK_NEAR(mid.x, (units[0].previousPosition.x + units[0].position.x) * 0.5f, 1e-4);
}

// ---------------------------------------------------------------------------
// Separation steering
// ---------------------------------------------------------------------------
TEST(Separation_PushesOverlappingUnitsApart)
{
    std::vector<Unit> units{ MakeUnit(0.0f, 0.0f), MakeUnit(10.0f, 0.0f) };
    float prev = Dist(units[0].position, units[1].position);

    for (int t = 0; t < 40; ++t)
    {
        SimulateTick(units, FIXED_DT);
        const float d = Dist(units[0].position, units[1].position);
        CHECK(d >= prev - 1e-4f); // 거리가 줄어들지 않는다
        prev = d;
    }
    CHECK(NoBodyOverlap(units));
    // 대칭으로 밀려난다 (질량중심 유지)
    CHECK_NEAR(units[0].position.x + units[1].position.x, 10.0f, 1e-3);
}

TEST(Separation_HandlesIdenticalPositions)
{
    // 완전히 같은 좌표: 0으로 나누기 없이(NaN 없이) 분리돼야 한다
    std::vector<Unit> units{ MakeUnit(50.0f, 50.0f), MakeUnit(50.0f, 50.0f) };
    RunTicks(units, 60);

    for (const Unit& u : units)
    {
        CHECK(std::isfinite(u.position.x));
        CHECK(std::isfinite(u.position.y));
    }
    CHECK(NoBodyOverlap(units));
}

TEST(Speed_IsClampedToUnitMaxSpeed)
{
    // 한 점에 많이 겹쳐 놓아 separation이 크게 더해져도 틱당 이동량은 UNIT_MAX_SPEED*dt 이하
    std::vector<Unit> units;
    for (int i = 0; i < 6; ++i)
    {
        units.push_back(MakeUnit(static_cast<float>(i) * 0.5f, 0.0f));
        units.back().target    = Vector2{ 1000.0f, 0.0f };
        units.back().hasTarget = true;
    }

    for (int t = 0; t < 20; ++t)
    {
        SimulateTick(units, FIXED_DT);
        for (const Unit& u : units)
        {
            CHECK(Dist(u.position, u.previousPosition) <= UNIT_MAX_SPEED * FIXED_DT + 1e-3f);
        }
    }
}

// ---------------------------------------------------------------------------
// 이동 명령 / 대형
// ---------------------------------------------------------------------------
TEST(MoveCommand_NoSelectionDoesNothing)
{
    std::vector<Unit> units = CreateInitialUnits();
    CHECK(!IssueMoveCommand(units, Vector2{ 100.0f, 100.0f }));
    for (const Unit& u : units) CHECK(!u.hasTarget);
}

TEST(MoveCommand_OnlySelectedUnitsGetTargets)
{
    std::vector<Unit> units = CreateInitialUnits();
    units[1].selected = true;
    units[5].selected = true;

    CHECK(IssueMoveCommand(units, Vector2{ 200.0f, -50.0f }));
    for (size_t i = 0; i < units.size(); ++i)
    {
        CHECK(units[i].hasTarget == (i == 1 || i == 5));
    }
}

TEST(MoveCommand_FormationCenteredAndSpaced)
{
    std::vector<Unit> units = CreateInitialUnits();
    for (Unit& u : units) u.selected = true;

    const Vector2 click{ 300.0f, 200.0f };
    CHECK(IssueMoveCommand(units, click));

    // 8기 -> 3열 3행 격자: 행/열 중심이 클릭 지점, 슬롯 간 최소 간격 = FORMATION_SPACING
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
    std::vector<Unit> units = CreateInitialUnits();
    for (Unit& u : units) u.selected = true;
    IssueMoveCommand(units, Vector2{ 600.0f, -400.0f });

    RunTicks(units, 20 * 10); // 10초
    for (const Unit& u : units)
    {
        CHECK(Dist(u.position, u.target) <= 2.0f);
    }
    CHECK(NoBodyOverlap(units));
}

// ---------------------------------------------------------------------------
// 결정론: 같은 입력 -> 비트 단위로 같은 결과
// ---------------------------------------------------------------------------
TEST(Determinism_SameInputsSameResult)
{
    auto run = []() {
        std::vector<Unit> units = CreateInitialUnits();
        for (size_t i = 0; i < units.size(); i += 2) units[i].selected = true;
        IssueMoveCommand(units, Vector2{ -250.0f, 180.0f });
        RunTicks(units, 50);
        for (Unit& u : units) u.selected = !u.selected;
        IssueMoveCommand(units, Vector2{ 40.0f, 40.0f }); // 두 그룹이 교차하게
        RunTicks(units, 150);
        return units;
    };

    const std::vector<Unit> a = run();
    const std::vector<Unit> b = run();
    CHECK(a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i)
    {
        CHECK(std::memcmp(&a[i].position, &b[i].position, sizeof(Vector2)) == 0);
        CHECK(std::memcmp(&a[i].previousPosition, &b[i].previousPosition, sizeof(Vector2)) == 0);
    }
}

int main(int argc, char** argv)
{
    return rts_test::RunAll(argc, argv);
}
