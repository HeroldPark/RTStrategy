// ============================================================================
//  unit.h - 유닛 데이터
// ============================================================================
#pragma once

#include "core/config.h"
#include "core/math_util.h"
#include "raylib.h"

#include <cstdint>

namespace rts
{

struct Unit
{
    // --- 식별자: "핸들 = 인덱스 + 세대(generation)" 패턴을 엿보기 위한 필드 ---
    // 실제 RTS에서는 std::vector가 재할당되거나 유닛이 제거되어 슬롯이 재사용된다.
    // 인덱스만 들고 있으면 그 사이 다른 유닛이 들어와 "유령 참조"가 생기기 쉽다.
    // 그래서 (index, generation) 두 값을 핸들로 저장해 두고,
    //   UnitHandle { int index; std::uint32_t generation; }
    //   bool IsValid = units[index].generation == handle.generation;
    // 처럼 세대가 다르면 무효로 처리하는 방식을 실무에서 쓴다.
    // 이 스타터는 단순히 vector 인덱스를 그대로 순회하되, 필드만 미리 준비해 둔다.
    std::uint32_t id         = 0;   // 고유 ID (로그/디버깅용)
    std::uint32_t generation = 1;   // 슬롯 세대 번호 (재사용 감지용)

    Vector2 position{ 0.0f, 0.0f };         // 현재(시뮬레이션) 위치
    Vector2 previousPosition{ 0.0f, 0.0f }; // 직전 틱 위치 (렌더 보간용)
    Vector2 target{ 0.0f, 0.0f };           // 이동 목표 위치
    bool    hasTarget = false;              // true면 지정된 목표(target)가 있음 (도착 후에도 유지)
    float   radius    = UNIT_RADIUS;        // 충돌/선택 반경
    bool    selected  = false;              // 선택 여부
    Color   color     = SKYBLUE;            // 유닛 색상
};

// 이전 틱 위치와 현재 틱 위치 사이를 alpha(0~1)로 보간한 "그리는 위치".
// 시뮬레이션은 20Hz로만 갱신되지만 렌더링은 60fps이므로, 이 보간 덕분에 부드럽게 움직인다.
inline Vector2 RenderPositionOf(const Unit& u, float alpha)
{
    return LerpVec2(u.previousPosition, u.position, alpha);
}

} // namespace rts
