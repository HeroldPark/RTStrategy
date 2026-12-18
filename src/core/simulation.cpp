// ============================================================================
//  simulation.cpp - 고정 틱(20Hz) 게임 시뮬레이션
// ============================================================================
#include "core/simulation.h"

#include <cmath>

namespace rts
{

std::vector<Unit> CreateInitialUnits()
{
    // 월드 원점 주변에 4 x 2 = 8기를 두 줄로 배치한다 (윗줄 하늘색, 아랫줄 주황색).
    const int   columns  = 4;
    const float spacing  = 44.0f;
    const float originX  = -(columns - 1) * 0.5f * spacing; // -66
    const float originY  = -0.5f * spacing;                 // -22

    std::vector<Unit> units;
    units.reserve(INITIAL_UNIT_COUNT);

    for (int i = 0; i < INITIAL_UNIT_COUNT; ++i)
    {
        const int col = i % columns;
        const int row = i / columns;

        Unit u;
        u.id               = static_cast<std::uint32_t>(i + 1);
        u.generation       = 1;
        u.position         = Vector2{ originX + col * spacing, originY + row * spacing };
        u.previousPosition = u.position;
        u.target           = u.position;
        u.hasTarget        = false;
        u.radius           = UNIT_RADIUS;
        u.selected         = false;
        u.color            = (row == 0) ? SKYBLUE : ORANGE;
        units.push_back(u);
    }

    return units;
}

void SimulateTick(std::vector<Unit>& units, float dt)
{
    const int count = static_cast<int>(units.size());

    // 이번 틱에 각 유닛이 갖길 원하는 속도를 모아 둔다.
    std::vector<Vector2> velocity(units.size(), Vector2{ 0.0f, 0.0f });

    // ------------------------------------------------------------------
    // 1) 이동 명령이 있는 유닛: 목표 방향으로 UNIT_SPEED
    // ------------------------------------------------------------------
    for (int i = 0; i < count; ++i)
    {
        Unit& u = units[i];
        u.previousPosition = u.position; // 렌더 보간용: 직전 틱 위치 저장

        if (!u.hasTarget) continue;

        const Vector2 toTarget = Vec2Sub(u.target, u.position);
        const float   dist     = std::sqrt(LengthSq(toTarget));

        if (dist <= ARRIVE_RADIUS)
        {
            // 도착 반경 안: 이번 틱의 이동 속도는 0.
            // hasTarget은 지우지 않는다. 도착한 뒤 다른 유닛에게 밀려나더라도
            // 이 목표(대형 슬롯)로 다시 돌아오게 하기 위해서다.
            continue;
        }

        // 남은 거리가 한 틱 이동량보다 짧으면 남은 거리만큼만 가서 정확히 목표에 닿는다.
        float speed = UNIT_SPEED;
        if (dist < speed * dt) speed = dist / dt;

        velocity[i].x += (toTarget.x / dist) * speed;
        velocity[i].y += (toTarget.y / dist) * speed;
    }

    // ------------------------------------------------------------------
    // 2) Separation steering: 유닛끼리 겹치지 않도록 밀어내는 힘
    //    - 모든 쌍(i < j)을 한 번씩 검사해 두 유닛에 반대 방향으로 적용한다.
    //    - "개인 공간(minDist)" 안에 들어오면 겹친 비율에 비례해 밀어낸다.
    // ------------------------------------------------------------------
    for (int i = 0; i < count; ++i)
    {
        for (int j = i + 1; j < count; ++j)
        {
            const Unit& a = units[i];
            const Unit& b = units[j];

            const Vector2 diff    = Vec2Sub(a.position, b.position); // b -> a 방향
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

    // ------------------------------------------------------------------
    // 3) 속도 제한 후 위치 적분 (고정 dt)
    // ------------------------------------------------------------------
    for (int i = 0; i < count; ++i)
    {
        Vector2 v = velocity[i];
        const float speedSq = LengthSq(v);
        if (speedSq > UNIT_MAX_SPEED * UNIT_MAX_SPEED)
        {
            const float scale = UNIT_MAX_SPEED / std::sqrt(speedSq);
            v.x *= scale;
            v.y *= scale;
        }

        units[i].position.x += v.x * dt;
        units[i].position.y += v.y * dt;
    }
}

bool IssueMoveCommand(std::vector<Unit>& units, Vector2 worldTarget)
{
    // 선택된 유닛 모으기
    std::vector<int> selectedIndices;
    for (int i = 0; i < static_cast<int>(units.size()); ++i)
    {
        if (units[i].selected) selectedIndices.push_back(i);
    }
    if (selectedIndices.empty()) return false;

    // 모두 같은 점을 목표로 하면 도착 직전에 서로 밀치며 떨릴 수 있으므로,
    // 클릭 지점을 중심으로 격자 대형 슬롯을 계산해 유닛마다 조금씩 다른 목표를 준다.
    // (주행 중 겹침은 SimulateTick()의 separation steering이 완화한다.)
    const int count   = static_cast<int>(selectedIndices.size());
    const int columns = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count))));
    const int rows    = (count + columns - 1) / columns;

    for (int k = 0; k < count; ++k)
    {
        const int col = k % columns;
        const int row = k / columns;

        // 대형 전체의 중심이 클릭 지점에 오도록 슬롯 오프셋 계산 (화면 좌표처럼 +y가 아래)
        const float offsetX = (static_cast<float>(col) - (columns - 1) * 0.5f) * FORMATION_SPACING;
        const float offsetY = (static_cast<float>(row) - (rows - 1) * 0.5f) * FORMATION_SPACING;

        Unit& u = units[selectedIndices[k]];
        u.target    = Vector2{ worldTarget.x + offsetX, worldTarget.y + offsetY };
        u.hasTarget = true;
    }

    return true;
}

} // namespace rts
