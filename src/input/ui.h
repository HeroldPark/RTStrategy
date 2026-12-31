// ============================================================================
//  ui.h - 화면 UI의 배치 (버튼, 미니맵). 입력(클릭 판정)과 렌더링(그리기)이 함께 쓴다.
// ============================================================================
#pragma once

#include "core/world.h"
#include "input/keys.h"

#include <string>
#include <vector>

namespace rts
{

struct Selection;

enum class UiAction
{
    // 선택 유닛/건물 명령
    TrainWorker, TrainSoldier, TrainMarine, TrainFighter, TrainCarrier, TrainDrone,
    BuildBarracks, BuildAirfield, BuildDepot, AttackMove, Stop, Hold, Patrol,
    // 메뉴
    PlayVsAi, Sandbox, WatchAi, LoadGame, WatchReplay, Quit, Resume, SaveGame, Restart, MainMenu,
    // 화면 전역
    ToggleLanguage
};

struct UiButton
{
    Rectangle   rect{};
    UiAction    action = UiAction::Quit;
    std::string label;
    std::string tooltip;
};

enum class MenuKind { Main, Paused, Result };

std::vector<UiButton> CommandButtons(const World& world, const Selection& selection, const KeyBindings& keys,
                                      Language lang);
// hasSave / hasReplay: 불러올 파일이 있을 때만 해당 버튼을 보인다
std::vector<UiButton> MenuButtons(MenuKind kind, bool hasSave, bool hasReplay, Language lang);
// 화면 어디서나(메뉴/플레이 중) 보이는 한글/영어 전환 버튼. 라벨은 "누르면 바뀔 언어"를 보여 준다.
UiButton LanguageButton(Language current, int key);

Rectangle CommandPanelRect();
Rectangle LanguageButtonRect();
Rectangle MinimapRect(const TileMap& map);
Vector2   MinimapToWorld(const TileMap& map, Vector2 screen);
Vector2   WorldToMinimap(const TileMap& map, Vector2 world);

} // namespace rts
