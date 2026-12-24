// ============================================================================
//  match.h - 게임 시작 상태 만들기
// ============================================================================
#pragma once

#include "core/world.h"

namespace rts
{

// 맵의 광산과 양 팀 본진/일꾼을 배치한다. 승패 판정이 켜진다.
World CreateMatch(const MapData& data);

// 샌드박스: 작은 맵에서 10 대 10 병사 (승패 없음)
World CreateSandbox();

} // namespace rts
