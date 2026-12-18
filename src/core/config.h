// ============================================================================
//  config.h - 튜닝 상수 모음
//  값을 바꾸면 README.md "튜닝 포인트" 표도 함께 갱신한다.
// ============================================================================
#pragma once

namespace rts
{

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

} // namespace rts
