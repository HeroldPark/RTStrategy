// ============================================================================
//  test_helpers.h - 테스트 파일들이 함께 쓰는 헬퍼
// ============================================================================
#pragma once

#include "core/simulation.h"

#include <initializer_list>
#include <vector>

using namespace rts;

namespace test_util
{

inline float Dist(Vector2 a, Vector2 b)
{
    return std::sqrt(LengthSq(Vec2Sub(a, b)));
}

// 지상 평면 거리. 3D 전환 뒤 테스트는 대부분 높이를 무시한 거리로 판정한다.
inline float Dist(Vector3 a, Vector3 b)
{
    return std::sqrt(LengthSq(Vec2Sub(XY(a), XY(b))));
}

inline float Dist(Vector3 a, Vector2 b)
{
    return std::sqrt(LengthSq(Vec2Sub(XY(a), b)));
}

// 지정한 위치들에 유닛을 만든 월드 (슬롯 인덱스 = 나열 순서)
inline World MakeWorld(std::initializer_list<Vector2> positions)
{
    World world;
    for (Vector2 p : positions) SpawnUnit(world, p);
    return world;
}

// 명령 큐를 거치지 않고 목표만 직접 지정 (이동 규칙 자체를 검사할 때).
// 평면 좌표만 받는다: 높이는 지형에서 결정되므로 테스트가 신경 쓸 값이 아니다.
inline void SetTarget(Unit& u, float x, float y)
{
    u.order  = UnitOrder::Move;
    u.target = Vector3{ x, y, 0.0f };
}

inline void RunTicks(World& world, int ticks)
{
    for (int i = 0; i < ticks; ++i) SimulateTick(world, FIXED_DT);
}

// 살아 있는 모든 쌍이 서로 몸체(radius 합)만큼은 떨어져 있는지
inline bool NoBodyOverlap(const World& world)
{
    const std::vector<Unit>& units = world.units;
    for (size_t i = 0; i < units.size(); ++i)
        for (size_t j = i + 1; j < units.size(); ++j)
            if (units[i].alive && units[j].alive &&
                Dist(units[i].position, units[j].position) < units[i].radius + units[j].radius)
                return false;
    return true;
}

} // namespace test_util

using namespace test_util;
