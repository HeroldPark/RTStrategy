// ============================================================================
//  simulation.h - 고정 틱(20Hz) 게임 시뮬레이션
//
//  규칙: 이 모듈은 창/입력/시간 API(GetFrameTime, GetTime, IsKeyDown, GetMousePosition,
//        GetRandomValue 등)를 호출하지 않는다. 그래야 결정론이 유지되고, 창 없이
//        단위 테스트(tests/)에서 그대로 돌릴 수 있다. raylib는 Vector2/Color 타입만 쓴다.
// ============================================================================
#pragma once

#include "core/world.h"

namespace rts
{

// 월드 원점 주변에 INITIAL_UNIT_COUNT(8)기를 4 x 2로 배치한다 (맵 없음, 테스트용).
World CreateInitialWorld();

// 한 틱 진행:
//   명령 적용 -> 행동 결정(교전/채집/건설) -> 경로 계산(틱당 제한) -> 이동 + separation + 벽 충돌
//   -> 공격/사망 -> 채집/건설/생산 -> 승패 판정 -> world.tick 증가
// 각 유닛의 previousPosition은 이동 전에 갱신된다(렌더 보간 계약).
void SimulateTick(World& world, float dt);

} // namespace rts
