// ============================================================================
//  input.cpp - 입력 처리(프레임 단위)와 카메라
// ============================================================================
#include "input/input.h"

#include "core/simulation.h"

#include <cmath>

namespace rts
{

Camera2D CreateCamera()
{
    Camera2D camera{};
    camera.target   = Vector2{ 0.0f, 0.0f };
    camera.offset   = Vector2{ GetScreenWidth() * 0.5f, GetScreenHeight() * 0.5f };
    camera.rotation = 0.0f;
    camera.zoom     = 1.0f;
    return camera;
}

void UpdateCameraInput(Camera2D& camera, float frameTime)
{
    // 창 크기가 바뀌어도 월드 원점이 항상 화면 중앙에 오도록 offset을 화면 절반으로 유지한다.
    // (GetScreenToWorld2D는 이 offset을 포함해 변환하므로 선택/명령 좌표도 자동으로 맞는다.)
    camera.offset = Vector2{ GetScreenWidth() * 0.5f, GetScreenHeight() * 0.5f };

    // --- WASD / 방향키 카메라 이동 ---
    Vector2 pan{ 0.0f, 0.0f };
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))  pan.x -= 1.0f;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) pan.x += 1.0f;
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP))    pan.y -= 1.0f;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN))  pan.y += 1.0f;

    const float panLength = std::sqrt(LengthSq(pan));
    if (panLength > 0.0f)
    {
        pan.x /= panLength; // 대각선 이동도 같은 속도가 되도록 정규화
        pan.y /= panLength;

        // 화면 기준 이동 속도가 일정하도록 줌으로 나눈다 (줌아웃 상태일수록 더 멀리 이동).
        const float speed = CAMERA_PAN_SPEED / camera.zoom;
        camera.target.x += pan.x * speed * frameTime;
        camera.target.y += pan.y * speed * frameTime;
    }

    // --- 마우스 휠 줌: 커서 아래의 월드 좌표가 그대로 남도록 target을 보정 ---
    const float wheel = GetMouseWheelMove();
    if (wheel != 0.0f)
    {
        const Vector2 mouseScreen = GetMousePosition();

        // 줌 전: 커서가 가리키는 월드 좌표
        const Vector2 worldBefore = GetScreenToWorld2D(mouseScreen, camera);

        // 줌 적용 (휠 위 = 양수 = 줌 인)
        camera.zoom = ClampF(camera.zoom * std::pow(ZOOM_STEP, wheel),
                             CAMERA_MIN_ZOOM, CAMERA_MAX_ZOOM);

        // 줌 후: 같은 화면 좌표가 가리키는 월드 좌표는 줌이 바뀌었기 때문에 달라져 있다.
        const Vector2 worldAfter = GetScreenToWorld2D(mouseScreen, camera);

        // 줌 전 커서 아래에 있던 월드 좌표가 줌 후에도 커서 아래에 오도록 target을 이동
        camera.target.x += worldBefore.x - worldAfter.x;
        camera.target.y += worldBefore.y - worldAfter.y;
    }
}

void UpdateSelectionInput(std::vector<Unit>& units, const Camera2D& camera,
                          SelectionInput& input, float alpha)
{
    const Vector2 mouseScreen = GetMousePosition();

    // --- 왼쪽 버튼 누름: 드래그 시작점 기록 ---
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        input.dragging          = true;
        input.dragStartScreen   = mouseScreen;
        input.dragCurrentScreen = mouseScreen;
    }

    if (input.dragging)
    {
        input.dragCurrentScreen = mouseScreen;
    }

    // --- 왼쪽 버튼 뗌: 클릭이면 단일 선택, 많이 움직였으면 드래그 박스 선택 ---
    if (input.dragging && IsMouseButtonReleased(MOUSE_BUTTON_LEFT))
    {
        input.dragging = false;

        // Shift를 누르고 있으면 기존 선택을 유지한 채 추가/토글한다.
        const bool additive = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);

        const float dragDx    = input.dragCurrentScreen.x - input.dragStartScreen.x;
        const float dragDy    = input.dragCurrentScreen.y - input.dragStartScreen.y;
        const float dragDistSq = dragDx * dragDx + dragDy * dragDy;

        if (dragDistSq < CLICK_DRAG_THRESHOLD_PX * CLICK_DRAG_THRESHOLD_PX)
        {
            // ---------- 단일 클릭 ----------
            // 화면 좌표 -> 월드 좌표 변환은 반드시 GetScreenToWorld2D를 사용한다.
            // (camera의 offset/target/zoom을 모두 정확히 반영해 준다.)
            const Vector2 worldMouse = GetScreenToWorld2D(mouseScreen, camera);

            int   picked      = -1;
            float bestDistSq  = 0.0f;

            for (int i = 0; i < static_cast<int>(units.size()); ++i)
            {
                const Unit&   u         = units[i];
                const Vector2 renderPos = RenderPositionOf(u, alpha);

                // 화면에서 ±CLICK_PADDING_PX 만큼의 여유를 주기 위해 줌으로 나눈 월드 반경 사용
                const float pickRadius = u.radius + CLICK_PADDING_PX / camera.zoom;

                if (CheckCollisionPointCircle(worldMouse, renderPos, pickRadius))
                {
                    const float d = LengthSq(Vec2Sub(worldMouse, renderPos));
                    if (picked < 0 || d < bestDistSq)
                    {
                        picked     = i;
                        bestDistSq = d;
                    }
                }
            }

            if (picked >= 0)
            {
                if (additive)
                {
                    // Shift + 클릭: 해당 유닛 선택 상태 토글
                    units[picked].selected = !units[picked].selected;
                }
                else
                {
                    for (Unit& u : units) u.selected = false;
                    units[picked].selected = true;
                }
            }
            else if (!additive)
            {
                // 빈 땅 클릭: 선택 해제
                for (Unit& u : units) u.selected = false;
            }
        }
        else
        {
            // ---------- 드래그 박스 선택 ----------
            // 화면의 두 모서리를 각각 월드 좌표로 변환한 뒤 정규화된 월드 사각형을 만든다.
            // (박스 자체는 그리기에 화면 좌표를 쓰고, 판정에는 이 월드 사각형을 쓴다.)
            const Vector2 worldStart = GetScreenToWorld2D(input.dragStartScreen, camera);
            const Vector2 worldEnd   = GetScreenToWorld2D(input.dragCurrentScreen, camera);
            const Rectangle worldBox = MakeRectFromPoints(worldStart, worldEnd);

            if (!additive)
            {
                for (Unit& u : units) u.selected = false;
            }

            for (Unit& u : units)
            {
                const Vector2 renderPos = RenderPositionOf(u, alpha);

                // 유닛 원이 박스에 조금이라도 걸치면 선택
                if (CheckCollisionCircleRec(renderPos, u.radius, worldBox))
                {
                    u.selected = true;
                }
            }
        }
    }
}

void UpdateMoveCommandInput(std::vector<Unit>& units, const Camera2D& camera, MoveMarker& marker)
{
    if (!IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) return;

    // 우클릭한 화면 좌표를 월드 좌표로 변환
    const Vector2 worldTarget = GetScreenToWorld2D(GetMousePosition(), camera);
    if (IssueMoveCommand(units, worldTarget))
    {
        // 명령이 실제로 내려졌을 때만 클릭한 지점에 도착 지점 마커 표시
        marker.position = worldTarget;
        marker.timeLeft = MOVE_MARKER_LIFETIME;
    }
}

} // namespace rts
