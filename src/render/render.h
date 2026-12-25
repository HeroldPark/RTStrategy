// ============================================================================
//  render.h - 렌더링 (최대 60fps)
//
//  규칙: Draw 함수는 게임 상태를 바꾸지 않는다(const로만 받음).
//        움직이는 대상은 보간된 위치(RenderPositionOf)로 그린다.
//        월드는 3D(BeginMode3D)로, HUD/메뉴/미니맵은 화면 공간 2D로 그린다.
//        시뮬레이션 좌표(z-up)를 raylib 3D API(y-up)에 넘길 때는 반드시 ToRay()를 거친다.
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

// 그리기 전용 상태: 슬롯별로 유닛이 마지막으로 바라본 방향 (멈춰 있을 때도 유지).
// 20Hz 시뮬레이션과 달리 프레임마다 부드럽게 돌려야 해서 각도를 실수로 들고 있는다.
struct RenderCache
{
    std::vector<std::uint32_t> ids;
    std::vector<float>         yaw; // raylib y축 회전 각도 (도). 모델의 앞면은 로컬 +X
};

// --- 리소스 (창 생성 뒤 LoadRenderAssets, CloseWindow 전에 UnloadRenderAssets) ---
// 실행 파일 옆 assets/의 폰트와 그림. 없으면 기본 폰트와 도형으로 대체한다.
void LoadRenderAssets();
void UnloadRenderAssets();

// --- 월드 공간 (안에서 BeginMode3D/EndMode3D까지 처리한다) ---
void DrawWorld(const World& world, const RtsCamera& camera, const InputState& state, RenderCache& cache,
               float alpha);

// --- 화면 공간 (DrawWorld 뒤에 호출) ---
void DrawHud(const World& world, const InputState& state, const RtsCamera& camera, const SimStats& stats,
             float speed, const char* modeLabel);
// languageKey: 언어 전환 버튼 툴팁에 보여 줄 단축키 (사용자 설정 키 그대로)
void DrawMenu(MenuKind kind, const char* title, const char* subtitle, bool hasSave, bool hasReplay, Language lang,
              int languageKey);

} // namespace rts
