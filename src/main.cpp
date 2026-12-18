// ============================================================================
//  Raylib RTS Starter  (C++17 + raylib 5.5)
//  WSL2 Ubuntu + CMake에서 바로 빌드·실행할 수 있는 최소 RTS 엔진 골격
// ----------------------------------------------------------------------------
//  [구조 한눈에 보기]
//   1. 상수/설정        : 화면, 고정 틱(FIXED_DT), 유닛/카메라 튜닝 값
//   2. 유닛 데이터      : std::vector<Unit> (id / generation 필드로 핸들 패턴 엿보기)
//   3. 시뮬레이션(20Hz) : SimulateTick() - 이동, separation steering, 위치 적분
//   4. 입력(프레임 단위) : 카메라 이동/줌, 클릭·드래그 박스 선택, 우클릭 이동 명령
//   5. 렌더링(최대 60fps): 월드(격자/도착 마커/유닛) + 화면 HUD
//   6. main()           : accumulator 패턴으로 시뮬레이션 틱과 렌더링을 분리
// ============================================================================

#include "raylib.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace
{
// ----------------------------------------------------------------------------
// 1. 상수 / 설정
// ----------------------------------------------------------------------------

// --- 화면과 루프 ---
constexpr int   SCREEN_WIDTH   = 1280;
constexpr int   SCREEN_HEIGHT  = 720;
constexpr int   TARGET_FPS     = 60;             // 렌더링 목표 프레임레이트
constexpr float FIXED_DT       = 1.0f / 20.0f;   // 시뮬레이션 고정 틱: 20Hz (0.05초)
constexpr float MAX_FRAME_TIME = 0.25f;          // 프레임이 크게 튈 때 몰아서 도는 것 방지

// --- 유닛 ---
constexpr float UNIT_RADIUS        = 14.0f;   // 월드 단위
constexpr float UNIT_SPEED         = 160.0f;  // 이동 속도 (월드 단위/초)
constexpr float UNIT_MAX_SPEED     = 240.0f;  // separation이 더해진 뒤 허용할 최대 속도
constexpr float ARRIVE_RADIUS      = 1.0f;    // 목표 도착 판정 반경 (월드 단위)
constexpr float SEPARATION_MARGIN  = 4.0f;    // 유닛 사이 최소 여유 (개인 공간)
constexpr float SEPARATION_SPEED   = 120.0f;  // 겹쳤을 때 밀어내는 최대 속도
constexpr float FORMATION_SPACING  = UNIT_RADIUS * 2.0f + 8.0f; // 이동 대형 간격
constexpr int   INITIAL_UNIT_COUNT = 8;

// --- 카메라 ---
constexpr float CAMERA_PAN_SPEED = 520.0f; // zoom 1.0 기준 이동 속도 (월드 단위/초)
constexpr float CAMERA_MIN_ZOOM  = 0.35f;
constexpr float CAMERA_MAX_ZOOM  = 3.0f;
constexpr float ZOOM_STEP        = 1.12f;  // 휠 1칸당 줌 배율

// --- 입력 / 선택 ---
constexpr float CLICK_DRAG_THRESHOLD_PX = 6.0f; // 이보다 적게 움직이면 "클릭", 크면 "드래그 박스"
constexpr float CLICK_PADDING_PX        = 4.0f; // 클릭 판정 여유 (화면 픽셀, 줌으로 보정)

// --- 표시 요소 ---
constexpr float MOVE_MARKER_LIFETIME = 1.5f;  // 도착 지점 마커가 보이는 시간 (초)
constexpr float WORLD_GRID_SIZE      = 100.0f; // 배경 격자 간격 (월드 단위)

// ----------------------------------------------------------------------------
// 작은 수학 헬퍼 (raymath.h를 쓰지 않아도 되도록 직접 정의)
// ----------------------------------------------------------------------------
inline Vector2 Vec2Sub(Vector2 a, Vector2 b)
{
    return Vector2{ a.x - b.x, a.y - b.y };
}

inline float LengthSq(Vector2 v)
{
    return v.x * v.x + v.y * v.y;
}

inline Vector2 LerpVec2(Vector2 a, Vector2 b, float t)
{
    return Vector2{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
}

inline float ClampF(float value, float minValue, float maxValue)
{
    if (value < minValue) return minValue;
    if (value > maxValue) return maxValue;
    return value;
}

// 두 점을 꼭짓점으로 하는 사각형(항상 양수 width/height)을 만든다.
// 화면 좌표(드래그 박스)와 월드 좌표(선택 판정) 양쪽에 그대로 쓸 수 있다.
Rectangle MakeRectFromPoints(Vector2 a, Vector2 b)
{
    const float x = std::fmin(a.x, b.x);
    const float y = std::fmin(a.y, b.y);
    return Rectangle{ x, y, std::fabs(b.x - a.x), std::fabs(b.y - a.y) };
}

// ----------------------------------------------------------------------------
// 2. 유닛 데이터
// ----------------------------------------------------------------------------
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

// 왼쪽 버튼 클릭/드래그 상태 (입력 계층 전용)
struct SelectionInput
{
    bool    dragging = false;              // 왼쪽 버튼을 누르고 있는 동안 true
    Vector2 dragStartScreen{ 0.0f, 0.0f }; // 누른 순간의 화면 좌표
    Vector2 dragCurrentScreen{ 0.0f, 0.0f };
};

// 우클릭 이동 목표 지점 표시
struct MoveMarker
{
    Vector2 position{ 0.0f, 0.0f };
    float   timeLeft = 0.0f;               // 0보다 크면 화면에 표시
};

// ----------------------------------------------------------------------------
// 초기화 헬퍼
// ----------------------------------------------------------------------------
Camera2D CreateCamera()
{
    Camera2D camera{};
    camera.target   = Vector2{ 0.0f, 0.0f };
    camera.offset   = Vector2{ GetScreenWidth() * 0.5f, GetScreenHeight() * 0.5f };
    camera.rotation = 0.0f;
    camera.zoom     = 1.0f;
    return camera;
}

std::vector<Unit> CreateInitialUnits()
{
    // 월드 원점 주변에 4 x 2 = 8기를 두 줄로 배치한다 (윗줄 하늘색, 아랫줄 주황색).
    const int   columns  = 4;
    const float spacing  = 44.0f;
    const float originX  = -(columns - 1) * 0.5f * spacing; // -66
    const float originY  = -0.5f * spacing;                 // -22

    std::vector<Unit> units;
    units.reserve(INITIAL_UNIT_COUNT);

    for (int i = 0; i < INITIAL_UNIT_COUNT; ++i)
    {
        const int col = i % columns;
        const int row = i / columns;

        Unit u;
        u.id               = static_cast<std::uint32_t>(i + 1);
        u.generation       = 1;
        u.position         = Vector2{ originX + col * spacing, originY + row * spacing };
        u.previousPosition = u.position;
        u.target           = u.position;
        u.hasTarget        = false;
        u.radius           = UNIT_RADIUS;
        u.selected         = false;
        u.color            = (row == 0) ? SKYBLUE : ORANGE;
        units.push_back(u);
    }

    return units;
}

// 이전 틱 위치와 현재 틱 위치 사이를 alpha(0~1)로 보간한 "그리는 위치".
// 시뮬레이션은 20Hz로만 갱신되지만 렌더링은 60fps이므로, 이 보간 덕분에 부드럽게 움직인다.
inline Vector2 RenderPositionOf(const Unit& u, float alpha)
{
    return LerpVec2(u.previousPosition, u.position, alpha);
}

// ----------------------------------------------------------------------------
// 3. 고정 틱 시뮬레이션 (20Hz)
// ----------------------------------------------------------------------------
void SimulateTick(std::vector<Unit>& units, float dt)
{
    const int count = static_cast<int>(units.size());

    // 이번 틱에 각 유닛이 갖길 원하는 속도를 모아 둔다.
    std::vector<Vector2> velocity(units.size(), Vector2{ 0.0f, 0.0f });

    // ------------------------------------------------------------------
    // 1) 이동 명령이 있는 유닛: 목표 방향으로 UNIT_SPEED
    // ------------------------------------------------------------------
    for (int i = 0; i < count; ++i)
    {
        Unit& u = units[i];
        u.previousPosition = u.position; // 렌더 보간용: 직전 틱 위치 저장

        if (!u.hasTarget) continue;

        const Vector2 toTarget = Vec2Sub(u.target, u.position);
        const float   dist     = std::sqrt(LengthSq(toTarget));

        if (dist <= ARRIVE_RADIUS)
        {
            // 도착 반경 안: 이번 틱의 이동 속도는 0.
            // hasTarget은 지우지 않는다. 도착한 뒤 다른 유닛에게 밀려나더라도
            // 이 목표(대형 슬롯)로 다시 돌아오게 하기 위해서다.
            continue;
        }

        // 남은 거리가 한 틱 이동량보다 짧으면 남은 거리만큼만 가서 정확히 목표에 닿는다.
        float speed = UNIT_SPEED;
        if (dist < speed * dt) speed = dist / dt;

        velocity[i].x += (toTarget.x / dist) * speed;
        velocity[i].y += (toTarget.y / dist) * speed;
    }

    // ------------------------------------------------------------------
    // 2) Separation steering: 유닛끼리 겹치지 않도록 밀어내는 힘
    //    - 모든 쌍(i < j)을 한 번씩 검사해 두 유닛에 반대 방향으로 적용한다.
    //    - "개인 공간(minDist)" 안에 들어오면 겹친 비율에 비례해 밀어낸다.
    // ------------------------------------------------------------------
    for (int i = 0; i < count; ++i)
    {
        for (int j = i + 1; j < count; ++j)
        {
            const Unit& a = units[i];
            const Unit& b = units[j];

            const Vector2 diff    = Vec2Sub(a.position, b.position); // b -> a 방향
            const float   distSq  = LengthSq(diff);
            const float   minDist = a.radius + b.radius + SEPARATION_MARGIN;

            if (distSq >= minDist * minDist) continue;

            const float dist = std::sqrt(distSq);

            Vector2 dir;
            if (dist > 0.0001f)
            {
                dir = Vector2{ diff.x / dist, diff.y / dist };
            }
            else
            {
                // 정확히 같은 좌표일 때(0으로 나누기 방지) 황금각으로 임의의 방향을 만든다.
                const float angle = static_cast<float>(i) * 2.39996323f;
                dir = Vector2{ std::cos(angle), std::sin(angle) };
            }

            const float overlapRatio = (minDist - dist) / minDist; // 0(안 겹침) ~ 1(완전 겹침)
            const float pushSpeed    = overlapRatio * SEPARATION_SPEED;

            velocity[i].x += dir.x * pushSpeed;
            velocity[i].y += dir.y * pushSpeed;
            velocity[j].x -= dir.x * pushSpeed;
            velocity[j].y -= dir.y * pushSpeed;
        }
    }

    // ------------------------------------------------------------------
    // 3) 속도 제한 후 위치 적분 (고정 dt)
    // ------------------------------------------------------------------
    for (int i = 0; i < count; ++i)
    {
        Vector2 v = velocity[i];
        const float speedSq = LengthSq(v);
        if (speedSq > UNIT_MAX_SPEED * UNIT_MAX_SPEED)
        {
            const float scale = UNIT_MAX_SPEED / std::sqrt(speedSq);
            v.x *= scale;
            v.y *= scale;
        }

        units[i].position.x += v.x * dt;
        units[i].position.y += v.y * dt;
    }
}

// ----------------------------------------------------------------------------
// 4. 입력 처리 (프레임 단위)
// ----------------------------------------------------------------------------

// WASD/방향키 이동 + 마우스 휠 줌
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

// 왼쪽 클릭(단일 선택) / 왼쪽 드래그(박스 선택)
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

// 선택된 유닛들에게 이동 명령을 내리고 대형(formation) 목표를 배분한다.
bool IssueMoveCommand(std::vector<Unit>& units, Vector2 worldTarget, MoveMarker& marker)
{
    // 선택된 유닛 모으기
    std::vector<int> selectedIndices;
    for (int i = 0; i < static_cast<int>(units.size()); ++i)
    {
        if (units[i].selected) selectedIndices.push_back(i);
    }
    if (selectedIndices.empty()) return false;

    // 모두 같은 점을 목표로 하면 도착 직전에 서로 밀치며 떨릴 수 있으므로,
    // 클릭 지점을 중심으로 격자 대형 슬롯을 계산해 유닛마다 조금씩 다른 목표를 준다.
    // (주행 중 겹침은 SimulateTick()의 separation steering이 완화한다.)
    const int count   = static_cast<int>(selectedIndices.size());
    const int columns = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count))));
    const int rows    = (count + columns - 1) / columns;

    for (int k = 0; k < count; ++k)
    {
        const int col = k % columns;
        const int row = k / columns;

        // 대형 전체의 중심이 클릭 지점에 오도록 슬롯 오프셋 계산 (화면 좌표처럼 +y가 아래)
        const float offsetX = (static_cast<float>(col) - (columns - 1) * 0.5f) * FORMATION_SPACING;
        const float offsetY = (static_cast<float>(row) - (rows - 1) * 0.5f) * FORMATION_SPACING;

        Unit& u = units[selectedIndices[k]];
        u.target    = Vector2{ worldTarget.x + offsetX, worldTarget.y + offsetY };
        u.hasTarget = true;
    }

    // 클릭한 지점에 도착 지점 마커 표시
    marker.position = worldTarget;
    marker.timeLeft = MOVE_MARKER_LIFETIME;
    return true;
}

// 우클릭: 커서 위치로 선택 유닛 이동 명령
void UpdateMoveCommandInput(std::vector<Unit>& units, const Camera2D& camera, MoveMarker& marker)
{
    if (!IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) return;

    // 우클릭한 화면 좌표를 월드 좌표로 변환
    const Vector2 worldTarget = GetScreenToWorld2D(GetMousePosition(), camera);
    IssueMoveCommand(units, worldTarget, marker);
}

// ----------------------------------------------------------------------------
// 5. 렌더링
// ----------------------------------------------------------------------------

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

} // namespace

// ----------------------------------------------------------------------------
// 6. main: 고정 틱 시뮬레이션 vs 렌더링 분리 (accumulator 패턴)
// ----------------------------------------------------------------------------
int main(void)
{
    // 창 설정: 크기 조절 가능 + 4x MSAA(지원 시) + V-Sync(지원 시)
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Raylib RTS Starter");
    SetWindowMinSize(800, 480);
    SetTargetFPS(TARGET_FPS); // 렌더링은 최대 60fps

    // ---- 게임 상태 초기화 ----
    Camera2D         camera = CreateCamera();
    std::vector<Unit> units = CreateInitialUnits();
    SelectionInput   selectionInput;
    MoveMarker       moveMarker;

    int   tickCount   = 0;    // 지금까지 실행한 고정 틱 수 (HUD 표시용)
    float accumulator = 0.0f; // 렌더 프레임 시간을 모아 두는 버퍼

    // ---- 메인 루프 ----
    while (!WindowShouldClose()) // ESC 또는 창 닫기 버튼
    {
        // 프레임이 크게 튀어도(창 드래그, 일시 정지 등) 한 번에 너무 많은 틱이 몰리지 않게 제한
        const float frameTime = std::fmin(GetFrameTime(), MAX_FRAME_TIME);

        // 1) 카메라 입력 (프레젠테이션 계층: 프레임 시간 기준으로 움직임)
        UpdateCameraInput(camera, frameTime);

        // 2) 고정 틱 시뮬레이션:
        //    accumulator에 프레임 시간을 쌓고, FIXED_DT(0.05초)만큼 차면 그때마다 한 틱 실행.
        //    렌더링이 60fps든 144fps든 시뮬레이션 결과는 항상 20Hz로 동일하게 유지된다.
        accumulator += frameTime;
        while (accumulator >= FIXED_DT)
        {
            SimulateTick(units, FIXED_DT);
            accumulator -= FIXED_DT;
            ++tickCount;
        }

        // 다음 렌더 프레임에서 "직전 틱 <-> 현재 틱" 사이를 얼마나 보간할지 (0.0 ~ 1.0)
        const float alpha = accumulator / FIXED_DT;

        // 3) 마우스 입력: 선택 / 이동 명령
        //    여기서 바꾼 유닛 상태는 다음 시뮬레이션 틱부터 반영된다.
        UpdateSelectionInput(units, camera, selectionInput, alpha);
        UpdateMoveCommandInput(units, camera, moveMarker);
        if (moveMarker.timeLeft > 0.0f)
        {
            moveMarker.timeLeft = std::fmax(0.0f, moveMarker.timeLeft - frameTime);
        }

        // 4) 렌더링
        BeginDrawing();
        {
            ClearBackground(Color{ 20, 23, 32, 255 });

            // --- 월드 공간 (Camera2D 변환 적용) ---
            BeginMode2D(camera);
            {
                DrawWorldGrid(camera);
                DrawMoveMarker(moveMarker);
                DrawUnits(units, alpha);
            }
            EndMode2D();

            // --- 화면 공간 (카메라 영향 없음) ---
            DrawSelectionBoxOverlay(selectionInput);
            DrawHud(units, camera, tickCount);
        }
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
