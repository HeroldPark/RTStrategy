// ============================================================================
//  simulation.h - 고정 틱(20Hz) 게임 시뮬레이션
//
//  규칙: 이 모듈은 창/입력/시간 API(GetFrameTime, GetTime, IsKeyDown, GetMousePosition,
//        GetRandomValue 등)를 호출하지 않는다. 그래야 결정론이 유지되고, 창 없이
//        단위 테스트(tests/)에서 그대로 돌릴 수 있다. raylib는 Vector2/Color 타입만 쓴다.
// ============================================================================
#pragma once

#include "core/unit.h"

#include <vector>

namespace rts
{

// 월드 원점 주변에 INITIAL_UNIT_COUNT(8)기를 4 x 2로 배치한다 (윗줄 하늘색, 아랫줄 주황색).
std::vector<Unit> CreateInitialUnits();

// 한 틱 진행: 목표 추종(seek) -> separation steering -> UNIT_MAX_SPEED 제한 -> 위치 적분.
// 각 유닛의 previousPosition은 이동 전에 갱신된다(렌더 보간 계약).
void SimulateTick(std::vector<Unit>& units, float dt);

// 선택된 유닛들에게 worldTarget을 중심으로 한 격자 대형 슬롯을 목표로 배분한다.
// 선택된 유닛이 없으면 아무것도 바꾸지 않고 false를 반환한다.
bool IssueMoveCommand(std::vector<Unit>& units, Vector2 worldTarget);

} // namespace rts
