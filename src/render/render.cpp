// ============================================================================
//  render.cpp - 렌더링 (최대 60fps)
// ============================================================================
#include "render/render.h"

#include <cmath>

namespace rts
{

// 월드 격자: 현재 화면에 보이는 범위만 계산해 선을 그린다.
void DrawWorldGrid(const Camera2D& camera)
{
    // 회전 없는 2D 카메라이므로 화면 좌상단/우하단을 월드 좌표로 변환하면 보이는 영역이 된다.
    const Vector2 topLeft     = GetScreenToWorld2D(Vector2{ 0.0f, 0.0f }, camera);
    const Vector2 bottomRight = GetScreenToWorld2D(
        Vector2{ static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()) }, camera);

    const int firstX = static_cast<int>(std::floor(topLeft.x / WORLD_GRID_SIZE));
    const int lastX  = static_cast<int>(std::ceil(bottomRight.x / WORLD_GRID_SIZE));
    const int firstY = static_cast<int>(std::floor(topLeft.y / WORLD_GRID_SIZE));
    const int lastY  = static_cast<int>(std::ceil(bottomRight.y / WORLD_GRID_SIZE));

    const Color gridColor = Color{ 44, 50, 66, 255 };
    const Color axisColor = Color{ 78, 90, 120, 255 };

    for (int gx = firstX; gx <= lastX; ++gx)
    {
        const float x = static_cast<float>(gx) * WORLD_GRID_SIZE;
        DrawLineV(Vector2{ x, topLeft.y }, Vector2{ x, bottomRight.y },
                  (gx == 0) ? axisColor : gridColor);
    }
    for (int gy = firstY; gy <= lastY; ++gy)
    {
        const float y = static_cast<float>(gy) * WORLD_GRID_SIZE;
        DrawLineV(Vector2{ topLeft.x, y }, Vector2{ bottomRight.x, y },
                  (gy == 0) ? axisColor : gridColor);
    }
}

// 우클릭 도착 지점 마커 (맥동하는 고리 + 중심점 + 네 방향 눈금)
void DrawMoveMarker(const MoveMarker& marker)
{
    if (marker.timeLeft <= 0.0f) return;

    // 마지막 0.35초 동안 서서히 사라지게 한다.
    const float alpha     = ClampF(marker.timeLeft / 0.35f, 0.0f, 1.0f);
    const Color ringColor = Fade(GREEN, alpha);

    const float pulse       = 1.0f + 0.12f * std::sin(static_cast<float>(GetTime()) * 12.0f);
    const float outerRadius = 11.0f * pulse;
    const float innerRadius = outerRadius - 2.0f;

    DrawRing(marker.position, innerRadius, outerRadius, 0.0f, 360.0f, 24, ringColor);
    DrawCircleV(marker.position, 2.5f, ringColor);

    const float tickInner = outerRadius + 3.0f;
    const float tickOuter = outerRadius + 8.0f;
    const Vector2 p = marker.position;
    DrawLineV(Vector2{ p.x - tickOuter, p.y }, Vector2{ p.x - tickInner, p.y }, ringColor);
    DrawLineV(Vector2{ p.x + tickInner, p.y }, Vector2{ p.x + tickOuter, p.y }, ringColor);
    DrawLineV(Vector2{ p.x, p.y - tickOuter }, Vector2{ p.x, p.y - tickInner }, ringColor);
    DrawLineV(Vector2{ p.x, p.y + tickInner }, Vector2{ p.x, p.y + tickOuter }, ringColor);
}

// 유닛 본체와 선택 표시 고리
void DrawUnits(const std::vector<Unit>& units, float alpha)
{
    // 1패스: 본체 (previousPosition <-> position을 alpha로 보간한 위치에 그린다)
    for (const Unit& u : units)
    {
        const Vector2 p = RenderPositionOf(u, alpha);

        DrawCircleV(p, u.radius, u.color);
        DrawCircleLinesV(p, u.radius, Fade(BLACK, 0.65f));       // 외곽선
        DrawCircleV(p, u.radius * 0.35f, Fade(WHITE, 0.35f));    // 가운데 점
    }

    // 2패스: 선택된 유닛 위에 금색 고리를 덮어 그린다 (다른 유닛 몸체에 가려지지 않도록)
    for (const Unit& u : units)
    {
        if (!u.selected) continue;

        const Vector2 p = RenderPositionOf(u, alpha);
        DrawRing(p, u.radius + 3.0f, u.radius + 5.0f, 0.0f, 360.0f, 32, GOLD);
    }
}

// 드래그 박스 (화면 좌표 기준 오버레이)
void DrawSelectionBoxOverlay(const SelectionInput& input)
{
    if (!input.dragging) return;

    const float dx = input.dragCurrentScreen.x - input.dragStartScreen.x;
    const float dy = input.dragCurrentScreen.y - input.dragStartScreen.y;
    if (dx * dx + dy * dy < CLICK_DRAG_THRESHOLD_PX * CLICK_DRAG_THRESHOLD_PX)
    {
        return; // 아직 단순 클릭 범위 -> 박스 그리지 않음
    }

    const Rectangle box = MakeRectFromPoints(input.dragStartScreen, input.dragCurrentScreen);
    DrawRectangleRec(box, Fade(SKYBLUE, 0.12f));
    DrawRectangleLinesEx(box, 1.5f, Fade(SKYBLUE, 0.9f));
}

// 화면 HUD: FPS, Tick, 선택 수, 조작법
// 참고: raylib 기본 폰트에는 한글 글리프가 없어서 HUD 텍스트는 영어로 표시한다.
//       (한글 HUD가 필요하면 TTF를 LoadFontEx로 불러 한글 코드포인트를 등록해 사용)
void DrawHud(const std::vector<Unit>& units, const Camera2D& camera, int tickCount)
{
    int selectedCount = 0;
    for (const Unit& u : units)
    {
        if (u.selected) ++selectedCount;
    }

    constexpr int kMargin  = 12;
    constexpr int kPadding = 12;

    // ---------------- 좌측 상단: 상태 패널 ----------------
    const char* statusText = TextFormat("FPS %d   |   Tick %d   |   Selected %d / %d   |   Zoom %.2fx",
                                        GetFPS(), tickCount, selectedCount,
                                        static_cast<int>(units.size()), camera.zoom);

    const int statusWidth = MeasureText(statusText, 16);
    const Rectangle statusPanel{
        static_cast<float>(kMargin),
        static_cast<float>(kMargin),
        static_cast<float>(statusWidth + kPadding * 2),
        72.0f
    };

    DrawRectangleRec(statusPanel, Fade(BLACK, 0.55f));
    DrawRectangleLinesEx(statusPanel, 1.0f, Fade(RAYWHITE, 0.20f));
    DrawText("RAYLIB RTS STARTER", kMargin + kPadding, kMargin + 10, 18, GOLD);
    DrawText(statusText, kMargin + kPadding, kMargin + 38, 16, RAYWHITE);

    // ---------------- 좌측 하단: 조작법 패널 ----------------
    const char* helpLines[] = {
        "[LMB] Click / Drag  : select units   (Shift: add / toggle)",
        "[RMB]               : move selected units",
        "[WASD / Arrow Keys] : pan camera",
        "[Mouse Wheel]       : zoom in / out      [Esc] : quit",
    };
    constexpr int kHelpLineCount  = static_cast<int>(sizeof(helpLines) / sizeof(helpLines[0]));
    constexpr int kHelpFontSize   = 15;
    constexpr int kHelpLineHeight = 22;

    int helpTextWidth = 0;
    for (int i = 0; i < kHelpLineCount; ++i)
    {
        const int w = MeasureText(helpLines[i], kHelpFontSize);
        if (w > helpTextWidth) helpTextWidth = w;
    }

    const float helpPanelHeight = 34.0f + kHelpLineCount * kHelpLineHeight + 8.0f;
    const Rectangle helpPanel{
        static_cast<float>(kMargin),
        static_cast<float>(GetScreenHeight() - kMargin) - helpPanelHeight,
        static_cast<float>(helpTextWidth + kPadding * 2),
        helpPanelHeight
    };

    DrawRectangleRec(helpPanel, Fade(BLACK, 0.55f));
    DrawRectangleLinesEx(helpPanel, 1.0f, Fade(RAYWHITE, 0.20f));

    const int helpX = static_cast<int>(helpPanel.x) + kPadding;
    int       helpY = static_cast<int>(helpPanel.y) + 9;

    DrawText("CONTROLS", helpX, helpY, 16, GOLD);
    helpY += 24;
    for (int i = 0; i < kHelpLineCount; ++i)
    {
        DrawText(helpLines[i], helpX, helpY, kHelpFontSize, RAYWHITE);
        helpY += kHelpLineHeight;
    }
}

} // namespace rts
