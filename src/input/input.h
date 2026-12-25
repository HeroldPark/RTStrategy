// ============================================================================
//  input.h - 입력 처리(프레임 단위)와 카메라
//
//  규칙: 마우스 좌표는 월드 상태에 닿기 전에 반드시 ScreenRayToGround로 지상 좌표로 바꾼다.
//        입력은 World의 유닛을 직접 바꾸지 않고 명령(core/command.h)만 큐에 넣는다.
//        선택과 컨트롤 그룹은 입력 계층의 상태이며 UnitHandle로 저장한다.
// ============================================================================
#pragma once

#include "core/world.h"
#include "input/ui.h"

#include <array>
#include <vector>

namespace rts
{

// 왼쪽 버튼 클릭/드래그 상태
struct SelectionInput
{
    bool    dragging = false;              // 왼쪽 버튼을 누르고 있는 동안 true
    Vector2 dragStartScreen{ 0.0f, 0.0f }; // 누른 순간의 화면 좌표
    Vector2 dragCurrentScreen{ 0.0f, 0.0f };
};

// 명령 목표 지점 표시 (프레젠테이션 상태 - 프레임 시간으로 줄어든다)
struct MoveMarker
{
    Vector2 position{ 0.0f, 0.0f };
    float   timeLeft = 0.0f;               // 0보다 크면 화면에 표시
    bool    attack   = false;              // 공격 명령이면 빨간색
};

// 현재 선택한 개체 (인덱스 오름차순)
struct Selection
{
    std::vector<UnitHandle> units;

    bool Contains(UnitHandle handle) const;
};

// 컨트롤 그룹 1~9
struct ControlGroups
{
    std::array<std::vector<UnitHandle>, 9> groups;
    int    lastRecalled = -1;  // 두 번 누르기 판정용
    double lastTime     = 0.0;
};

enum class InputMode { Normal, AttackMove, Place, Patrol };

// 입력에 대한 소리 (main이 재생한 뒤 None으로 돌린다)
enum class Cue { None, Click, Command, Error };

// 게임 한 판 동안의 입력/화면 상태
struct InputState
{
    SelectionInput selectionInput;
    Selection      selection;
    ControlGroups  groups;
    MoveMarker     marker;
    InputMode      mode         = InputMode::Normal;
    UnitKind       placing      = UnitKind::Depot; // mode == Place일 때
    const char*    message      = "";              // 안내/오류 문구
    Cue            cue          = Cue::None;
    KeyBindings    keys;                          // 사용자 설정
    Language       language     = Language::Korean; // 사용자 설정 (F10으로 전환)
    float          messageTime  = 0.0f;
    bool           showPaths    = false;           // F3
    bool           showHelp     = false;           // F1
    bool           minimapDrag  = false;
    bool           spectator    = false;           // 관전/리플레이: 선택만 가능, 안개 없음
    bool           sandbox      = false;           // F2/Delete 허용
};

// 지면 위의 focus를 비스듬히 내려다보는 RTS 궤도 카메라.
// 시뮬레이션과 같은 z-up 좌표로 기술하고, 그릴 때만 ToCamera3D로 raylib Camera3D(y-up)를 만든다.
struct RtsCamera
{
    Vector2 focus{ 0.0f, 0.0f };            // 바라보는 지상 평면 좌표 (높이는 지형에서 가져온다)
    float   distance = CAMERA_START_DIST;   // focus까지의 거리 = 줌
    float   yaw      = 0.0f;                // 수평 회전 (도)
    float   pitch    = CAMERA_PITCH_DEG;    // 내려다보는 각도 (90 = 바로 위)
};

RtsCamera CreateCamera();

// 이 카메라로 월드를 그릴 때 쓸 raylib 카메라. 렌더와 입력이 똑같은 투영을 쓰도록 한 곳에서 만든다.
Camera3D ToCamera3D(const RtsCamera& camera, const TileMap& map);

// 화면 좌표에서 쏜 광선이 지형과 만나는 지상 평면 좌표. 맞지 않으면 false.
// 마우스로 월드를 가리키는 모든 입력(이동 명령, 건물 배치, 클릭 선택)이 이것을 거친다.
bool ScreenRayToGround(const RtsCamera& camera, const TileMap& map, Vector2 screen, Vector2& out);

// WASD/방향키, 화면 가장자리 스크롤, 휠 줌, 수평 회전. 맵 밖으로 나가지 않는다.
void UpdateCameraInput(RtsCamera& camera, const TileMap& map, const KeyBindings& keys, float frameTime);

// 선택, 컨트롤 그룹, 미니맵, 버튼, 단축키, 명령. 판정은 보간된 렌더 위치 기준이라 alpha가 필요하다.
void UpdateGameInput(World& world, RtsCamera& camera, InputState& state, float alpha, float frameTime);

// 공격 이동/배치 모드를 취소했으면 true (Esc를 일시정지에 쓰기 전에 확인)
bool CancelMode(InputState& state);

// 화면에 보여 줄 시야의 팀 (0 = 모두 보임)
inline int ViewTeam(const InputState& state) { return (state.spectator || state.sandbox) ? TEAM_NEUTRAL : TEAM_PLAYER; }

} // namespace rts
