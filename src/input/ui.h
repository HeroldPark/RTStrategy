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
    TrainWorker, TrainSoldier, BuildBarracks, BuildDepot, AttackMove, Stop, Hold,
    // 메뉴
    PlayVsAi, Sandbox, WatchAi, LoadGame, WatchReplay, Quit, Resume, SaveGame, Restart, MainMenu
};

struct UiButton
{
    Rectangle   rect{};
    UiAction    action = UiAction::Quit;
    std::string label;
    std::string tooltip;
};

enum class MenuKind { Main, Paused, Result };

std::vector<UiButton> CommandButtons(const World& world, const Selection& selection, const KeyBindings& keys);
// hasSave / hasReplay: 불러올 파일이 있을 때만 해당 버튼을 보인다
std::vector<UiButton> MenuButtons(MenuKind kind, bool hasSave, bool hasReplay);

Rectangle CommandPanelRect();
Rectangle MinimapRect(const TileMap& map);
Vector2   MinimapToWorld(const TileMap& map, Vector2 screen);
Vector2   WorldToMinimap(const TileMap& map, Vector2 world);

} // namespace rts
