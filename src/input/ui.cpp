// ============================================================================
//  ui.cpp - 화면 UI 배치
// ============================================================================
#include "input/ui.h"

#include "input/input.h"

#include <algorithm>
#include <utility>

namespace rts
{

Rectangle CommandPanelRect()
{
    constexpr float width = 560.0f, height = 112.0f;
    // 오른쪽 아래 미니맵과 겹치지 않게 가운데보다 왼쪽까지만
    const float x = std::max(12.0f, std::min((GetScreenWidth() - width) * 0.5f, GetScreenWidth() - width - 260.0f));
    return Rectangle{ x, GetScreenHeight() - height - 12.0f, width, height };
}

std::vector<UiButton> CommandButtons(const World& world, const Selection& selection, const KeyBindings& keys,
                                      Language lang)
{
    bool hasWorker = false, hasMobile = false, hasBase = false, hasBarracks = false;
    for (UnitHandle h : selection.units)
    {
        const Unit* u = Resolve(world, h);
        if (u == nullptr || u->team != TEAM_PLAYER) continue;
        if (!IsStructure(u->kind)) hasMobile = true;
        if (u->kind == UnitKind::Worker) hasWorker = true;
        if (u->kind == UnitKind::Base && u->complete) hasBase = true;
        if (u->kind == UnitKind::Barracks && u->complete) hasBarracks = true;
    }

    std::vector<UiButton> buttons;
    const Rectangle panel = CommandPanelRect();
    float x = panel.x + 12.0f;
    auto add = [&](UiAction action, const char* label, int key, std::string tooltip) {
        buttons.push_back({ Rectangle{ x, panel.y + panel.height - 42.0f, 104.0f, 32.0f }, action,
                            std::string(Tr(lang, label)) + " [" + KeyName(key) + "]", std::move(tooltip) });
        x += 108.0f;
    };
    // 비용과 시간은 rules.json의 현재 값
    auto price = [lang](UnitKind kind) {
        const KindStats& s = StatsOf(kind);
        return Tr(lang, "광물 ") + std::to_string(s.cost) + " · " + std::to_string(s.buildTicks / 20) +
               Tr(lang, "초");
    };

    if (hasMobile)
    {
        add(UiAction::AttackMove, "공격", keys.attackMove, Tr(lang, "지점까지 가며 만나는 적을 공격"));
        add(UiAction::Stop, "정지", keys.stop, Tr(lang, "이동과 경유지 취소"));
        add(UiAction::Hold, "고수", keys.hold, Tr(lang, "자리를 지키며 사거리 안의 적만 공격"));
        add(UiAction::Patrol, "순찰", keys.patrol, Tr(lang, "지점과 지금 자리를 왕복, 만나는 적은 자동 교전"));
        if (hasWorker)
        {
            add(UiAction::BuildBarracks, "병영", keys.buildBarracks, Tr(lang, "병사 생산 · ") + price(UnitKind::Barracks));
            add(UiAction::BuildDepot, "보급고", keys.buildDepot,
                Tr(lang, "인구 +") + std::to_string(StatsOf(UnitKind::Depot).supplyProvided) + " · " +
                    price(UnitKind::Depot));
        }
    }
    else
    {
        if (hasBase)
            add(UiAction::TrainWorker, "일꾼", keys.train, Tr(lang, "광물 채집과 건설 · ") + price(UnitKind::Worker));
        if (hasBarracks)
            add(UiAction::TrainSoldier, "병사", keys.train, Tr(lang, "전투 유닛 · ") + price(UnitKind::Soldier));
    }
    return buttons;
}

std::vector<UiButton> MenuButtons(MenuKind kind, bool hasSave, bool hasReplay, Language lang)
{
    std::vector<std::pair<UiAction, const char*>> items;
    switch (kind)
    {
    case MenuKind::Main:
        items = { { UiAction::PlayVsAi, "AI와 대전" }, { UiAction::Sandbox, "샌드박스 (10 대 10)" },
                  { UiAction::WatchAi, "AI 대 AI 관전" } };
        if (hasSave) items.push_back({ UiAction::LoadGame, "저장한 게임 불러오기" });
        if (hasReplay) items.push_back({ UiAction::WatchReplay, "마지막 리플레이 보기" });
        items.push_back({ UiAction::Quit, "종료" });
        break;
    case MenuKind::Paused:
        items = { { UiAction::Resume, "계속하기" }, { UiAction::SaveGame, "저장" } };
        if (hasSave) items.push_back({ UiAction::LoadGame, "불러오기" });
        items.push_back({ UiAction::Restart, "다시 시작" });
        items.push_back({ UiAction::MainMenu, "메인 메뉴" });
        break;
    case MenuKind::Result:
        items = { { UiAction::Restart, "다시 하기" } };
        if (hasReplay) items.push_back({ UiAction::WatchReplay, "리플레이 보기" });
        items.push_back({ UiAction::MainMenu, "메인 메뉴" });
        break;
    }

    std::vector<UiButton> buttons;
    float y = GetScreenHeight() * 0.5f - 90.0f;
    for (const auto& item : items)
    {
        buttons.push_back({ Rectangle{ GetScreenWidth() * 0.5f - 140.0f, y, 280.0f, 42.0f }, item.first,
                            Tr(lang, item.second), {} });
        y += 50.0f;
    }
    return buttons;
}

Rectangle LanguageButtonRect() { return Rectangle{ GetScreenWidth() - 66.0f, 52.0f, 54.0f, 26.0f }; }

UiButton LanguageButton(Language current, int key)
{
    // 라벨은 눌렀을 때 바뀔 언어로 보여 준다
    const char* label = current == Language::Korean ? "EN" : "KO";
    return UiButton{ LanguageButtonRect(), UiAction::ToggleLanguage, label,
                      std::string(Tr(current, "언어 전환")) + " [" + KeyName(key) + "]" };
}

Rectangle MinimapRect(const TileMap& map)
{
    float width = 220.0f, height = 165.0f;
    if (map.Enabled())
    {
        const float scale = std::min(width / map.width, height / map.height);
        width  = map.width * scale;
        height = map.height * scale;
    }
    return Rectangle{ GetScreenWidth() - width - 12.0f, GetScreenHeight() - height - 12.0f, width, height };
}

Vector2 MinimapToWorld(const TileMap& map, Vector2 screen)
{
    const Rectangle r = MinimapRect(map);
    const Vector2 lo = map.Min(), hi = map.Max();
    return Vector2{ lo.x + ClampF((screen.x - r.x) / r.width, 0.0f, 1.0f) * (hi.x - lo.x),
                    lo.y + ClampF((screen.y - r.y) / r.height, 0.0f, 1.0f) * (hi.y - lo.y) };
}

Vector2 WorldToMinimap(const TileMap& map, Vector2 world)
{
    const Rectangle r = MinimapRect(map);
    const Vector2 lo = map.Min(), hi = map.Max();
    return Vector2{ r.x + (world.x - lo.x) / (hi.x - lo.x) * r.width,
                    r.y + (world.y - lo.y) / (hi.y - lo.y) * r.height };
}

} // namespace rts
