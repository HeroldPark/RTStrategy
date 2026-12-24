// ============================================================================
//  render.h - 렌더링 (최대 60fps)
//
//  규칙: Draw 함수는 게임 상태를 바꾸지 않는다(const로만 받음).
//        움직이는 대상은 보간된 위치(RenderPositionOf)로 그린다.
//        HUD 텍스트는 render.cpp의 Text()로 그린다 (폰트에 ASCII + 한글 2350자가 있다).
// ============================================================================
#pragma once

#include "input/input.h"

#include <cstdint>
#include <vector>

namespace rts
{

// 최근 틱들의 시뮬레이션 시간 (main 루프가 재서 채운다)
struct SimStats
{
    float averageMs = 0.0f;
    float peakMs    = 0.0f;
};

// 그리기 전용 상태: 슬롯별로 유닛이 마지막으로 향한 방향 (멈춰 있을 때도 유지)
struct RenderCache
{
    std::vector<std::uint32_t> ids;
    std::vector<std::uint8_t>  facing; // 0 = 오른쪽, 시계 방향 8단계
};

// --- 리소스 (창 생성 뒤 LoadRenderAssets, CloseWindow 전에 UnloadRenderAssets) ---
// 실행 파일 옆 assets/의 폰트와 그림. 없으면 기본 폰트와 도형으로 대체한다.
void LoadRenderAssets();
void UnloadRenderAssets();

// --- 월드 공간 (BeginMode2D 안에서 호출) ---
void DrawWorld(const World& world, const Camera2D& camera, const InputState& state, RenderCache& cache,
               float alpha);

// --- 화면 공간 (EndMode2D 뒤에 호출) ---
void DrawHud(const World& world, const InputState& state, const Camera2D& camera, const SimStats& stats,
             float speed, const char* modeLabel);
void DrawMenu(MenuKind kind, const char* title, const char* subtitle, bool hasSave, bool hasReplay);

} // namespace rts
