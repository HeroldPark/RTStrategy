// ============================================================================
//  Raylib RTS Starter  (C++17 + raylib 5.5)
//  WSL2 Ubuntu + CMake에서 바로 빌드·실행할 수 있는 최소 RTS 엔진 골격
// ----------------------------------------------------------------------------
//  [구조 한눈에 보기]
//   core/      -> rts_core 라이브러리 (창/입력/시간 API 금지, tests/에서 창 없이 단위 테스트)
//     config.h          : 화면, 고정 틱(FIXED_DT), 유닛/카메라 튜닝 값
//     math_util.h       : Vec2Sub, LengthSq, LerpVec2, ClampF, MakeRectFromPoints
//     unit.h            : Unit (id / generation 필드로 핸들 패턴 엿보기), RenderPositionOf
//     simulation.h/.cpp : (20Hz) CreateInitialUnits, SimulateTick, IssueMoveCommand
//   input/input.h/.cpp       : (프레임 단위) 카메라 이동/줌, 클릭·드래그 박스 선택, 우클릭 이동 명령
//   render/render.h/.cpp     : (최대 60fps) 월드(격자/도착 마커/유닛) + 화면 HUD
//   platform/platform.h/.cpp : 창 생성 (MSAA 미지원 드라이버 재시도, 실패 안내)
//   main.cpp                 : accumulator 패턴으로 시뮬레이션 틱과 렌더링을 분리
// ============================================================================

#include "core/config.h"
#include "input/input.h"
#include "platform/platform.h"
#include "render/render.h"
#include "core/simulation.h"

#include "raylib.h"

#include <cmath>
#include <vector>

int main(int /*argc*/, char* argv[])
{
    using namespace rts;

    InitGameWindow(argv); // 실패 시 반환하지 않음
    LoadHudFont();        // GPU 텍스처를 만들므로 창 생성 뒤에 호출 (실패 시 기본 폰트)

    // ---- 게임 상태 초기화 ----
    Camera2D          camera = CreateCamera();
    std::vector<Unit> units  = CreateInitialUnits();
    SelectionInput    selectionInput;
    MoveMarker        moveMarker;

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

    UnloadHudFont();
    CloseWindow();
    return 0;
}
