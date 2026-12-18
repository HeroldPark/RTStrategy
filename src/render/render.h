// ============================================================================
//  render.h - 렌더링 (최대 60fps)
//
//  규칙: Draw 함수는 게임 상태를 바꾸지 않는다(const로만 받음).
//        움직이는 대상은 보간된 위치(RenderPositionOf)로 그린다.
//        HUD 텍스트는 영어/ASCII만 (HUD 폰트를 ASCII 글리프만으로 만든다).
// ============================================================================
#pragma once

#include "input/input.h"
#include "core/unit.h"

#include <vector>

namespace rts
{

// --- 리소스 (창 생성 뒤 LoadHudFont, CloseWindow 전에 UnloadHudFont) ---
// 실행 파일 옆 assets/fonts/NotoSans-Regular.ttf를 불러온다. 실패하면 raylib 기본 폰트로 대체.
void LoadHudFont();
void UnloadHudFont();

// --- 월드 공간 (BeginMode2D 안에서 호출) ---
void DrawWorldGrid(const Camera2D& camera);
void DrawMoveMarker(const MoveMarker& marker);
void DrawUnits(const std::vector<Unit>& units, float alpha);

// --- 화면 공간 (EndMode2D 뒤에 호출) ---
void DrawSelectionBoxOverlay(const SelectionInput& input);
void DrawHud(const std::vector<Unit>& units, const Camera2D& camera, int tickCount);

} // namespace rts
