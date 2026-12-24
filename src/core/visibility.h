// ============================================================================
//  visibility.h - 전장의 안개 (팀별 타일 시야)
//
//  world.fog가 false면 모두 보인다 (테스트, 샌드박스). team 0(관전)도 모두 보인다.
// ============================================================================
#pragma once

#include "core/world.h"

namespace rts
{

constexpr int VISIBILITY_INTERVAL = 4; // 시야 갱신 주기 (틱)

void UpdateVisibility(World& world);

bool IsVisibleAt(const World& world, int team, Vector2 position);
bool IsExploredAt(const World& world, int team, Vector2 position);
// 지금 그 개체를 볼 수 있는지 (자기 팀은 항상, 건물은 어느 한 칸이라도 보이면)
bool CanSee(const World& world, int team, const Unit& unit);

} // namespace rts
