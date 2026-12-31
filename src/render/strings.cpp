// ============================================================================
//  strings.cpp - 한글 -> 영어 번역 표 (Tr). HUD/메뉴/버튼 문구가 쓰는 모든 한글 원문을
//  키로 등록해 둔다. 없는 키는 원문 그대로 돌려준다(화면이 깨지지 않게).
// ============================================================================
#include "input/keys.h"

#include <string>
#include <unordered_map>

namespace rts
{

namespace
{

const std::unordered_map<std::string, std::string>& Table()
{
    static const std::unordered_map<std::string, std::string> table = {
        // 유닛/건물 이름 (DisplayName, 버튼 라벨, 생산 대기열 표시가 함께 쓴다)
        { "일꾼", "Worker" },
        { "병사", "Soldier" },
        { "해병", "Marine" },
        { "전투기", "Fighter" },
        { "드론", "Drone" },
        { "항공모함", "Carrier" },
        { "본진", "Base" },
        { "병영", "Barracks" },
        { "공항", "Airfield" },
        { "보급고", "Depot" },
        { "광산", "Mine" },

        // 유닛 상태 (OrderText)
        { "대기", "Idle" },
        { "이동", "Move" },
        { "위치 고수", "Hold position" },
        { "공격", "Attack" },
        { "공격 이동", "Attack-move" },
        { "채집", "Gather" },
        { "건설", "Build" },
        { "순찰", "Patrol" },

        // 명령 패널 버튼 라벨/툴팁 (ui.cpp)
        { "정지", "Stop" },
        { "고수", "Hold" },
        { "지점까지 가며 만나는 적을 공격", "Attack enemies met on the way" },
        { "이동과 경유지 취소", "Cancel move and waypoints" },
        { "자리를 지키며 사거리 안의 적만 공격", "Hold position, attack only enemies in range" },
        { "지점과 지금 자리를 왕복, 만나는 적은 자동 교전", "Patrol between this spot and a point, auto-engages enemies met" },
        { "병사 생산 · ", "Train Soldier · " },
        { "전투기 생산 · ", "Train Fighter · " },
        { "지형을 무시하고 나는 전투 유닛 · ", "Flying combat unit, ignores terrain · " },
        { "드론 ", "Carries " },
        { "기를 싣고 나온다 · ", " drones when built · " },
        { "모함 격납고를 채운다 (최대 ", "Refill the carrier's bays (max " },
        { "기) · ", ") · " },
        { "드론 %d / %d (격납 %d)   출격 거리 %.0f", "Drones %d / %d (%d stowed)   Launch range %.0f" },
        { "인구 +", "Supply +" },
        { "광물 채집과 건설 · ", "Gather minerals and build · " },
        { "전투 유닛 · ", "Combat unit · " },
        { "지상 전투 유닛 (공중은 못 침) · ", "Ground combat unit (cannot hit air) · " },
        { "공중까지 쏘는 지상 유닛 · ", "Ground unit that can also hit air · " },
        { "공중을 칠 수 없습니다 (해병·전투기)", "These units cannot hit air (use Marines or Fighters)" },
        { "광물 ", "Minerals " },
        { "초", "s" },

        // 메뉴 항목 (ui.cpp MenuButtons)
        { "AI와 대전", "Play vs AI" },
        { "샌드박스 (10 대 10)", "Sandbox (10 vs 10)" },
        { "AI 대 AI 관전", "Watch AI vs AI" },
        { "저장한 게임 불러오기", "Load saved game" },
        { "마지막 리플레이 보기", "Watch last replay" },
        { "종료", "Quit" },
        { "계속하기", "Resume" },
        { "저장", "Save" },
        { "불러오기", "Load" },
        { "다시 시작", "Restart" },
        { "메인 메뉴", "Main menu" },
        { "다시 하기", "Play again" },
        { "리플레이 보기", "Watch replay" },

        // 유닛 정보 패널 (render.cpp DrawUnitInfo)
        { "남은 광물 %d", "Minerals left %d" },
        { "적 ", "Enemy " },
        { "체력 %d / %d", "HP %d / %d" },
        { "공사 %d%%  (일꾼으로 우클릭하면 이어 짓기)", "Building %d%%  (right-click with a worker to continue)" },
        { "%s 생산 %d%%   대기열 %d / %d", "%s production %d%%   queue %d / %d" },
        { "인구 +%d", "Supply +%d" },
        { "우클릭: 집결 지점 지정", "Right-click: set rally point" },
        { "공격 %d   사거리 %.0f   속도 %.0f", "Attack %d   Range %.0f   Speed %.0f" },
        { "%s · 광물 %d", "%s · Minerals %d" },
        { "고도 %d", "Elevation %d" },

        // 선택 패널 (render.cpp DrawSelectionPanel)
        { "선택:  일꾼 %d   보병 %d   공중 %d   건물 %d",
          "Selected:  Workers %d   Infantry %d   Air %d   Buildings %d" },
        { "격납고가 가득 찼습니다", "The carrier's bays are full" },
        { "전체 체력 %d%%", "Total HP %d%%" },

        // 도움말 (render.cpp DrawHelp)
        { "[왼쪽 클릭 / 드래그]", "[Left click / drag]" },
        { "선택   (Shift: 추가·토글)", "Select   (Shift: add/toggle)" },
        { "[오른쪽 클릭]", "[Right click]" },
        { "이동·공격·채집·집결   (Shift: 경유지)", "Move/attack/gather/rally   (Shift: waypoint)" },
        { "정지 / 위치 고수", "Stop / Hold position" },
        { "병영 / 보급고 / 공항 건설 (일꾼)", "Build Barracks / Depot / Airfield (worker)" },
        { "생산 (건물 선택)", "Train (select building)" },
        { "두 지점 왕복 순찰 (만나는 적은 자동 교전)", "Patrol back and forth (auto-engages enemies met)" },
        { "[Ctrl+1~9] / [1~9]", "[Ctrl+1-9] / [1-9]" },
        { "그룹 지정 / 선택  (두 번: 화면 이동)", "Set / select group  (twice: jump camera)" },
        { "화면 이동 (방향키, 가장자리, 휠 줌, 미니맵)", "Pan camera (arrow keys, edge, wheel zoom, minimap)" },
        { "화면 회전 (가운데 버튼 드래그)", "Rotate camera (middle-button drag)" },
        { "게임 속도", "Game speed" },
        { "빠른 저장 / 불러오기", "Quick save / load" },
        { "경로 표시", "Show paths" },
        { "[Esc]", "[Esc]" },
        { "취소 / 일시정지", "Cancel / pause" },
        { "병사 100기 생성 / 선택 제거", "Spawn 100 soldiers / remove selection" },

        // 상단 HUD 막대 (render.cpp DrawHud)
        { "%s   파랑 %d  /  빨강 %d", "%s   Blue %d  /  Red %d" },
        { "광물 %d     인구 %d / %d", "Minerals %d     Supply %d / %d" },
        { "%02d:%02d  x%.1f  |  FPS %d  |  Tick %llu  |  Sim %.2f ms (최대 %.2f)  |  유닛 %d  |  %s 도움말",
          "%02d:%02d  x%.1f  |  FPS %d  |  Tick %llu  |  Sim %.2f ms (max %.2f)  |  Units %d  |  %s Help" },
        { "공격 이동: 지점을 왼쪽 클릭 (Esc 취소)", "Attack-move: left-click a point (Esc to cancel)" },
        { "왼쪽 클릭으로 건물 배치 (Esc 취소)", "Left-click to place building (Esc to cancel)" },
        { "순찰: 왕복할 지점을 왼쪽 클릭 (Esc 취소)", "Patrol: left-click the far point (Esc to cancel)" },

        // 언어 전환 버튼
        { "언어 전환", "Switch language" },

        // main.cpp 안내 메시지/메뉴 제목
        { "저장한 게임을 불러왔습니다", "Loaded saved game" },
        { "저장했습니다", "Saved" },
        { "저장할 수 없습니다", "Cannot save" },
        { "불러올 수 없습니다", "Cannot load" },
        { "리플레이", "Replay" },
        { "샌드박스", "Sandbox" },
        { "관전", "Spectate" },
        { "적의 본진을 파괴하세요", "Destroy the enemy base" },
        { "맵 파일이 없습니다", "Map file not found" },
        { "일시정지", "Paused" },
        { "Esc: 계속하기", "Esc: Resume" },
        { "리플레이 끝", "Replay finished" },
        { "무승부", "Draw" },
        { "파랑 승리", "Blue wins" },
        { "빨강 승리", "Red wins" },
        { "승리", "Victory" },
        { "패배", "Defeat" },
        { "게임 시간 %02d:%02d", "Match time %02d:%02d" },
    };
    return table;
}

} // namespace

const char* Tr(Language lang, const char* korean)
{
    if (lang == Language::Korean || korean == nullptr) return korean;
    const auto it = Table().find(korean);
    return it != Table().end() ? it->second.c_str() : korean;
}

} // namespace rts
