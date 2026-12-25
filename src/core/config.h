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
constexpr float WAYPOINT_RADIUS    = UNIT_RADIUS; // 중간 경유지는 이만큼 가까워지면 다음 지점으로 넘어간다
constexpr int   DEBUG_SPAWN_COUNT  = 100;     // F2 한 번에 생성하는 유닛 수 (성능 확인용)

// --- 맵 / 경로탐색 ---
constexpr float TILE_SIZE           = 40.0f; // 타일 한 변 (월드 단위)
constexpr int   MAX_PATHS_PER_TICK  = 8;     // 한 틱에 계산하는 개별 경로 수
constexpr int   STUCK_TICKS         = 20;    // 이만큼 제자리면 경로를 다시 계산

// --- 지형 높이 (z축) ---
constexpr float TILE_HEIGHT_STEP  = 26.0f; // 고도 1단계당 월드 높이
constexpr int   MAX_TILE_LEVEL    = 9;     // 맵 파일에 쓸 수 있는 최대 고도 ('0'~'9')
constexpr int   MAX_WALKABLE_STEP = 1;     // 인접 타일 고도차가 이보다 크면 절벽: 통행 불가
constexpr float SLOPE_COST        = 1.6f;  // 경사 한 단계를 오르내릴 때 A* 비용 배수
constexpr float HIGH_GROUND_SIGHT = 1.25f; // 고지대에 선 유닛의 시야 배수 (단계당)
constexpr float FLIGHT_HEIGHT     = 110.0f; // 나는 유닛이 지형 위로 떠 있는 높이

// --- 드론 항공모함 ---
constexpr int   CARRIER_DRONES_START = 5;     // 완성될 때 싣고 나오는 드론 수
constexpr int   CARRIER_DRONES_MAX   = 10;    // 격납고 최대 (생산으로 여기까지 채운다)
constexpr float DRONE_LEASH          = 300.0f; // 드론이 모함에서 떨어질 수 있는 최대 거리
constexpr float DRONE_DOCK_RANGE     = 34.0f;  // 이만큼 가까워지면 모함에 다시 실린다

// --- 전투 / 경제 (비용·능력치 같은 밸런스 값은 core/rules.h + assets/data/rules.json) ---
constexpr float AGGRO_RANGE      = 220.0f; // 자동으로 적을 발견하는 거리
constexpr float INTERACT_MARGIN  = 10.0f;  // 건물/광산에 "붙었다"고 보는 여유
constexpr int   ACQUIRE_INTERVAL = 4;      // 적 탐색 주기 (틱)
constexpr float AUTO_GATHER_RANGE = 600.0f; // 건설을 마친 일꾼이 다시 캐러 가는 거리
constexpr int   MAX_QUEUE        = 5;      // 건물의 생산 대기열 길이

// --- 카메라 (3D: 지면의 초점을 비스듬히 내려다보는 궤도 카메라) ---
constexpr float CAMERA_PAN_SPEED  = 520.0f; // 기준 거리에서의 이동 속도 (월드 단위/초)
constexpr float CAMERA_FOV_DEG    = 50.0f;
constexpr float CAMERA_PITCH_DEG  = 57.0f;   // 지면을 내려다보는 각도 (90 = 바로 위)
constexpr float CAMERA_MIN_DIST   = 260.0f;  // 초점까지의 거리 = 줌 (가까움)
constexpr float CAMERA_MAX_DIST   = 2400.0f; // (멂)
constexpr float CAMERA_START_DIST = 900.0f;
constexpr float CAMERA_YAW_SPEED  = 100.0f;  // 초당 회전 각도 (Z/C 또는 가운데 버튼 드래그)
constexpr float ZOOM_STEP         = 1.12f;   // 휠 1칸당 거리 배율
constexpr float EDGE_SCROLL_PX    = 8.0f;    // 화면 가장자리 스크롤 폭

// --- 입력 / 선택 ---
constexpr float CLICK_DRAG_THRESHOLD_PX = 6.0f; // 이보다 적게 움직이면 "클릭", 크면 "드래그 박스"
constexpr float CLICK_PADDING_PX        = 4.0f; // 클릭 판정 여유 (화면 픽셀, 줌으로 보정)

constexpr float DOUBLE_TAP_TIME         = 0.35f; // 그룹 번호를 이 시간(초) 안에 두 번 누르면 카메라 이동

// --- 표시 요소 ---
constexpr float MOVE_MARKER_LIFETIME = 1.5f;  // 도착 지점 마커가 보이는 시간 (초)
constexpr float WORLD_GRID_SIZE      = 100.0f; // 배경 격자 간격 (월드 단위)

} // namespace rts
