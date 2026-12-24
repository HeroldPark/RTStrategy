// ============================================================================
//  render.cpp - 렌더링 (최대 60fps)
// ============================================================================
#include "render/render.h"

#include "core/visibility.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace rts
{

namespace
{
// ---------------------------------------------------------------------------
// 리소스 (프레젠테이션 계층이라 시뮬레이션 상태와 무관)
// ---------------------------------------------------------------------------
constexpr int kHudFontBaseSize = 32; // 아틀라스 래스터화 크기: 표시 크기보다 크게 만들어 축소해 그린다

Font      g_font{};
bool      g_fontLoaded = false;
Texture2D g_units{}, g_buildings{}, g_mine{}, g_tiles{};

Font HudFont() { return g_fontLoaded ? g_font : GetFontDefault(); }
float HudSpacing(float size) { return g_fontLoaded ? 0.0f : size / 10.0f; }

void Text(const char* text, float x, float y, float size, Color color)
{
    DrawTextEx(HudFont(), text, Vector2{ x, y }, size, HudSpacing(size), color);
}

float TextWidth(const char* text, float size)
{
    return MeasureTextEx(HudFont(), text, size, HudSpacing(size)).x;
}

Texture2D LoadSprite(const char* name)
{
    const char* path = TextFormat("%sassets/sprites/%s", GetApplicationDirectory(), name);
    Texture2D texture = LoadTexture(path);
    if (IsTextureValid(texture)) SetTextureFilter(texture, TEXTURE_FILTER_BILINEAR);
    return texture;
}

Color TeamColor(int team)
{
    if (team == TEAM_PLAYER) return SKYBLUE;
    if (team == TEAM_ENEMY) return Color{ 232, 86, 80, 255 };
    return Color{ 120, 200, 210, 255 };
}

const char* DisplayName(UnitKind kind)
{
    static const char* names[] = { "일꾼", "병사", "본진", "병영", "보급고", "광산" };
    return names[static_cast<int>(kind)];
}

void Sprite(Texture2D sheet, Rectangle source, Rectangle dest, Color tint = WHITE)
{
    DrawTexturePro(sheet, source, dest, Vector2{ 0.0f, 0.0f }, 0.0f, tint);
}

// units.png: 가로 8방향, 세로 (팀 2) x (일꾼, 병사) x (정지, 걷기1, 걷기2, 공격)
void UnitSprite(const Unit& u, int facing, int frame, Vector2 center, float scale, Color tint = WHITE)
{
    const int row = (u.team == TEAM_ENEMY ? 8 : 0) + (u.kind == UnitKind::Soldier ? 4 : 0) + frame;
    const float size = 48.0f * scale;
    Sprite(g_units, Rectangle{ facing * 48.0f, row * 48.0f, 48.0f, 48.0f },
           Rectangle{ center.x - size * 0.5f, center.y - size * 0.5f, size, size }, tint);
}

void StructureSprite(const Unit& u, Rectangle dest, Color tint)
{
    if (u.kind == UnitKind::Mine)
    {
        Sprite(g_mine, Rectangle{ 0.0f, 0.0f, 80.0f, 80.0f }, dest, tint);
        return;
    }
    const int column = static_cast<int>(u.kind) - static_cast<int>(UnitKind::Base);
    Sprite(g_buildings, Rectangle{ column * 128.0f, (u.team == TEAM_ENEMY ? 128.0f : 0.0f), 128.0f, 128.0f },
           dest, tint);
}

// ---------------------------------------------------------------------------
// 월드
// ---------------------------------------------------------------------------
struct TileRange { int x0, y0, x1, y1; };

TileRange VisibleTiles(const TileMap& map, const Camera2D& camera)
{
    const TileCoord lo = map.TileAt(GetScreenToWorld2D(Vector2{ 0.0f, 0.0f }, camera));
    const TileCoord hi = map.TileAt(GetScreenToWorld2D(
        Vector2{ static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()) }, camera));
    return TileRange{ std::max(lo.x, 0), std::max(lo.y, 0), std::min(hi.x, map.width - 1),
                      std::min(hi.y, map.height - 1) };
}

Rectangle TileRect(const TileMap& map, int x, int y)
{
    return Rectangle{ map.origin.x + x * TILE_SIZE, map.origin.y + y * TILE_SIZE, TILE_SIZE, TILE_SIZE };
}

void DrawTerrain(const TileMap& map, TileRange range)
{
    const bool textured = IsTextureValid(g_tiles);
    for (int y = range.y0; y <= range.y1; ++y)
    {
        for (int x = range.x0; x <= range.x1; ++x)
        {
            const bool wall = map.IsWall(x, y);
            const Rectangle r = TileRect(map, x, y);
            if (textured)
            {
                const unsigned variation = static_cast<unsigned>(x * 7 + y * 13 + x * y);
                const int column = wall ? 4 + static_cast<int>(variation % 2) : static_cast<int>(variation % 4);
                Sprite(g_tiles, Rectangle{ column * 40.0f, 0.0f, 40.0f, 40.0f }, r);
            }
            else
            {
                DrawRectangleRec(r, wall ? Color{ 92, 86, 78, 255 } : Color{ 30, 36, 46, 255 });
            }
        }
    }
}

// 안 가 본 곳은 거의 검게, 지금 보이지 않는 곳은 어둡게
void DrawFog(const World& world, TileRange range, int viewTeam)
{
    if (!world.fog || viewTeam == TEAM_NEUTRAL) return;
    const std::vector<std::uint8_t>& visible  = world.visible[viewTeam - 1];
    const std::vector<std::uint8_t>& explored = world.explored[viewTeam - 1];
    if (visible.empty()) return;

    for (int y = range.y0; y <= range.y1; ++y)
    {
        for (int x = range.x0; x <= range.x1; ++x)
        {
            const std::size_t i = static_cast<std::size_t>(y * world.map.width + x);
            if (visible[i]) continue;
            DrawRectangleRec(TileRect(world.map, x, y), Color{ 6, 8, 14, static_cast<unsigned char>(explored[i] ? 125 : 238) });
        }
    }
}

// 적 건물과 광산은 한 번 본 뒤에는 계속 보여 준다
bool StructureShown(const World& world, int viewTeam, const Unit& u)
{
    if (viewTeam == TEAM_NEUTRAL || !world.fog || u.team == viewTeam) return true;
    const int size = StatsOf(u.kind).tiles;
    for (int y = u.tileY; y < u.tileY + size; ++y)
        for (int x = u.tileX; x < u.tileX + size; ++x)
            if (IsExploredAt(world, viewTeam, world.map.CenterOf(TileCoord{ x, y }))) return true;
    return false;
}

void DrawHealthBar(Vector2 center, float width, float yOffset, int hp, int maxHp)
{
    const float ratio = ClampF(static_cast<float>(hp) / maxHp, 0.0f, 1.0f);
    const Vector2 p{ center.x - width * 0.5f, center.y - yOffset };
    DrawRectangleV(p, Vector2{ width, 4.0f }, Fade(BLACK, 0.7f));
    DrawRectangleV(p, Vector2{ width * ratio, 4.0f }, ratio > 0.5f ? GREEN : (ratio > 0.25f ? GOLD : RED));
}

void DrawStructure(const World& world, const Unit& u, bool selected)
{
    const Rectangle r = FootprintOf(u);
    const bool flash = u.hitTick != 0 && world.tick - u.hitTick < 3;

    if (IsTextureValid(g_buildings) && IsTextureValid(g_mine))
    {
        // 공사 중이면 옅게
        const Color tint = flash ? Color{ 255, 160, 160, 255 } : Fade(WHITE, u.complete ? 1.0f : 0.45f);
        StructureSprite(u, r, tint);
    }
    else
    {
        DrawRectangleRec(r, Fade(TeamColor(u.team), u.complete ? 0.55f : 0.2f));
        DrawRectangleLinesEx(r, 3.0f, TeamColor(u.team));
    }

    const KindStats& stats = StatsOf(u.kind);
    if (u.kind != UnitKind::Mine)
    {
        if (!u.complete || u.hp < stats.maxHp || selected)
            DrawHealthBar(u.position, r.width * 0.8f, r.height * 0.5f + 7.0f, u.hp, stats.maxHp);

        // 공사 / 생산 진행 막대
        float progress = -1.0f;
        if (!u.complete) progress = static_cast<float>(u.progress) / stats.buildTicks;
        else if (!u.queue.empty()) progress = static_cast<float>(u.progress) / StatsOf(u.queue.front()).buildTicks;
        if (progress >= 0.0f)
        {
            DrawRectangleV(Vector2{ r.x + 8.0f, r.y + r.height - 10.0f }, Vector2{ (r.width - 16.0f) * progress, 5.0f },
                           GOLD);
        }
    }

    if (selected)
    {
        DrawRectangleLinesEx(r, 2.0f, GOLD);
        if (u.hasRally && u.team == TEAM_PLAYER)
        {
            DrawLineV(u.position, u.rally, Fade(GREEN, 0.5f));
            DrawCircleLinesV(u.rally, 8.0f, GREEN);
        }
    }
}

int FacingOf(Vector2 direction)
{
    const float angle = std::atan2(direction.y, direction.x); // 화면 좌표라 시계 방향
    return (static_cast<int>(std::lround(angle / (PI / 4.0f))) + 8) % 8;
}

void DrawMobile(const World& world, const Unit& u, std::size_t slot, RenderCache& cache, float alpha,
                bool selected)
{
    const Vector2 p         = RenderPositionOf(u, alpha);
    const Vector2 step      = Vec2Sub(u.position, u.previousPosition);
    const bool    moving    = LengthSq(step) > 1.0f;
    const bool    attacking = u.attackTick != 0 && world.tick - u.attackTick < 4;
    const bool    flash     = u.hitTick != 0 && world.tick - u.hitTick < 3;

    if (cache.ids[slot] != u.id)
    {
        cache.ids[slot]    = u.id;
        cache.facing[slot] = static_cast<std::uint8_t>(u.team == TEAM_ENEMY ? 4 : 0);
    }
    if (attacking) cache.facing[slot] = static_cast<std::uint8_t>(FacingOf(Vec2Sub(u.attackPoint, u.position)));
    else if (moving) cache.facing[slot] = static_cast<std::uint8_t>(FacingOf(step));

    // 걷기: 1 -> 0 -> 2 -> 0, 4틱마다. 유닛마다 어긋나게
    static const int walk[] = { 1, 0, 2, 0 };
    const int frame = attacking ? 3 : (moving ? walk[((world.tick + u.id * 3) / 3) % 4] : 0);

    if (selected) DrawRing(p, u.radius + 3.0f, u.radius + 5.0f, 0.0f, 360.0f, 32, GOLD);

    if (IsTextureValid(g_units))
    {
        UnitSprite(u, cache.facing[slot], frame, p, 1.0f, flash ? Color{ 255, 150, 150, 255 } : WHITE);
    }
    else
    {
        DrawCircleV(p, u.radius, flash ? WHITE : TeamColor(u.team));
    }

    if (u.order == UnitOrder::Hold) DrawRectangleLinesEx(Rectangle{ p.x - 5.0f, p.y + u.radius, 10.0f, 6.0f }, 2.0f, GOLD);
    if (u.kind == UnitKind::Worker && u.carrying > 0)
        DrawPoly(Vector2{ p.x, p.y - u.radius }, 4, 5.0f, 0.0f, Color{ 150, 230, 240, 255 });
    if (u.hp < StatsOf(u.kind).maxHp || selected)
        DrawHealthBar(p, u.radius * 2.0f, u.radius + 10.0f, u.hp, StatsOf(u.kind).maxHp);
}

// 선택 유닛의 남은 이동 경로. F3이면 모든 유닛의 계산된 경로를 보여 준다.
void DrawPaths(const World& world, const InputState& state, float alpha)
{
    for (UnitHandle handle : state.selection.units)
    {
        const Unit* u = Resolve(world, handle);
        if (u == nullptr || u->waypoints.empty() ||
            (u->order != UnitOrder::Move && u->order != UnitOrder::AttackMove))
            continue;

        DrawLineV(RenderPositionOf(*u, alpha), u->target, Fade(GREEN, 0.35f));
        Vector2 from = u->target;
        DrawCircleV(from, 3.0f, Fade(GREEN, 0.8f));
        for (const Vector2& to : u->waypoints)
        {
            DrawLineV(from, to, Fade(GREEN, 0.35f));
            DrawCircleV(to, 3.0f, Fade(GREEN, 0.8f));
            from = to;
        }
    }

    if (!state.showPaths) return;
    for (const Unit& u : world.units)
    {
        if (!u.alive || IsStructure(u.kind) || !CanSee(world, ViewTeam(state), u)) continue;
        Vector2 from = RenderPositionOf(u, alpha);
        for (const Vector2& to : u.path)
        {
            DrawLineV(from, to, Fade(MAGENTA, 0.7f));
            DrawCircleV(to, 2.5f, MAGENTA);
            from = to;
        }
    }
}

// 명령 목표 지점 마커 (맥동하는 고리 + 중심점)
void DrawMarker(const MoveMarker& marker)
{
    if (marker.timeLeft <= 0.0f) return;

    const float fade  = ClampF(marker.timeLeft / 0.35f, 0.0f, 1.0f);
    const Color color = Fade(marker.attack ? RED : GREEN, fade);
    const float pulse = 1.0f + 0.12f * std::sin(static_cast<float>(GetTime()) * 12.0f);

    DrawRing(marker.position, 11.0f * pulse - 2.0f, 11.0f * pulse, 0.0f, 360.0f, 24, color);
    DrawCircleV(marker.position, 2.5f, color);
}

void DrawPlacementGhost(const World& world, const Camera2D& camera, const InputState& state)
{
    if (state.mode != InputMode::Place) return;

    const Vector2   mouse = GetScreenToWorld2D(GetMousePosition(), camera);
    const TileCoord t     = FootprintTile(world.map, state.placing, mouse);
    const float     size  = StatsOf(state.placing).tiles * TILE_SIZE;
    const Rectangle r{ world.map.origin.x + t.x * TILE_SIZE, world.map.origin.y + t.y * TILE_SIZE, size, size };
    const bool ok = BuildError(world, TEAM_PLAYER, state.placing, mouse) == nullptr;

    DrawRectangleRec(r, Fade(ok ? GREEN : RED, 0.3f));
    DrawRectangleLinesEx(r, 2.0f, ok ? GREEN : RED);
}

// ---------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------
void DrawPanel(Rectangle r)
{
    DrawRectangleRec(r, Fade(BLACK, 0.74f));
    DrawRectangleLinesEx(r, 1.0f, Fade(RAYWHITE, 0.20f));
}

void DrawButton(const UiButton& button, float fontSize)
{
    const bool hover = CheckCollisionPointRec(GetMousePosition(), button.rect);
    DrawRectangleRec(button.rect, hover ? Color{ 66, 80, 110, 255 } : Color{ 40, 48, 68, 255 });
    DrawRectangleLinesEx(button.rect, 1.0f, Fade(RAYWHITE, 0.35f));
    Text(button.label.c_str(), button.rect.x + (button.rect.width - TextWidth(button.label.c_str(), fontSize)) * 0.5f,
         button.rect.y + (button.rect.height - fontSize) * 0.5f, fontSize, RAYWHITE);
}

void DrawTooltip(const UiButton& button)
{
    if (button.tooltip.empty() || !CheckCollisionPointRec(GetMousePosition(), button.rect)) return;
    const float width = TextWidth(button.tooltip.c_str(), 16.0f) + 20.0f;
    const float x = ClampF(button.rect.x, 4.0f, GetScreenWidth() - width - 4.0f);
    const Rectangle box{ x, CommandPanelRect().y - 32.0f, width, 28.0f };
    DrawPanel(box);
    Text(button.tooltip.c_str(), box.x + 10.0f, box.y + 6.0f, 16.0f, RAYWHITE);
}

void DrawMinimap(const World& world, const Camera2D& camera, int viewTeam)
{
    const TileMap&  map = world.map;
    const Rectangle r   = MinimapRect(map);
    DrawPanel(Rectangle{ r.x - 3.0f, r.y - 3.0f, r.width + 6.0f, r.height + 6.0f });
    DrawRectangleRec(r, Color{ 36, 44, 46, 255 });

    const float cell = r.width / map.width;
    const bool  fog  = world.fog && viewTeam != TEAM_NEUTRAL && !world.visible[0].empty();
    for (int y = 0; y < map.height; ++y)
    {
        for (int x = 0; x < map.width; ++x)
        {
            const Vector2 p{ r.x + x * cell, r.y + y * cell };
            if (map.IsWall(x, y)) DrawRectangleV(p, Vector2{ cell, cell }, Color{ 120, 112, 100, 255 });
            const std::size_t i = static_cast<std::size_t>(y * map.width + x);
            if (fog && !world.visible[viewTeam - 1][i])
                DrawRectangleV(p, Vector2{ cell, cell },
                               Fade(BLACK, world.explored[viewTeam - 1][i] ? 0.45f : 0.85f));
        }
    }

    for (const Unit& u : world.units)
    {
        if (!u.alive) continue;
        if (IsStructure(u.kind) ? !StructureShown(world, viewTeam, u) : !CanSee(world, viewTeam, u)) continue;
        const Vector2 p = WorldToMinimap(map, u.position);
        const float size = IsStructure(u.kind) ? StatsOf(u.kind).tiles * cell : 3.0f;
        DrawRectangleV(Vector2{ p.x - size * 0.5f, p.y - size * 0.5f }, Vector2{ size, size }, TeamColor(u.team));
    }

    // 현재 화면이 보는 영역
    const Vector2 a = WorldToMinimap(map, GetScreenToWorld2D(Vector2{ 0.0f, 0.0f }, camera));
    const Vector2 b = WorldToMinimap(map, GetScreenToWorld2D(
        Vector2{ static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()) }, camera));
    const float x0 = std::max(a.x, r.x), y0 = std::max(a.y, r.y);
    const float x1 = std::min(b.x, r.x + r.width), y1 = std::min(b.y, r.y + r.height);
    DrawRectangleLinesEx(Rectangle{ x0, y0, x1 - x0, y1 - y0 }, 1.0f, RAYWHITE);
}

const char* OrderText(const Unit& u)
{
    switch (u.order)
    {
    case UnitOrder::Idle:       return "대기";
    case UnitOrder::Move:       return "이동";
    case UnitOrder::Hold:       return "위치 고수";
    case UnitOrder::Attack:     return "공격";
    case UnitOrder::AttackMove: return "공격 이동";
    case UnitOrder::Gather:     return "채집";
    case UnitOrder::Build:      return "건설";
    }
    return "";
}

// 한 개체의 초상과 상세 정보
void DrawUnitInfo(const Unit& u, Rectangle panel)
{
    const KindStats& stats = StatsOf(u.kind);
    const Rectangle portrait{ panel.x + 10.0f, panel.y + 8.0f, 56.0f, 56.0f };
    DrawRectangleRec(portrait, Color{ 30, 36, 52, 255 });
    if (IsStructure(u.kind))
    {
        if (IsTextureValid(g_buildings)) StructureSprite(u, portrait, WHITE);
    }
    else if (IsTextureValid(g_units))
    {
        UnitSprite(u, 0, 0, Vector2{ portrait.x + 28.0f, portrait.y + 28.0f }, 1.15f);
    }

    const float x = panel.x + 78.0f, y = panel.y + 8.0f;
    if (u.kind == UnitKind::Mine)
    {
        Text("광산", x, y, 20, GOLD);
        Text(TextFormat("남은 광물 %d", u.resources), x, y + 26, 17, RAYWHITE);
        return;
    }

    Text(TextFormat("%s%s", u.team == TEAM_ENEMY ? "적 " : "", DisplayName(u.kind)), x, y, 20, GOLD);
    Text(TextFormat("체력 %d / %d", u.hp, stats.maxHp), x + 130, y + 2, 17, RAYWHITE);

    if (!u.complete)
    {
        Text(TextFormat("공사 %d%%  (일꾼으로 우클릭하면 이어 짓기)", u.progress * 100 / stats.buildTicks),
             x, y + 28, 16, RAYWHITE);
    }
    else if (!u.queue.empty())
    {
        Text(TextFormat("%s 생산 %d%%   대기열 %d / %d", DisplayName(u.queue.front()),
                        u.progress * 100 / StatsOf(u.queue.front()).buildTicks, static_cast<int>(u.queue.size()),
                        MAX_QUEUE), x, y + 28, 16, RAYWHITE);
    }
    else if (IsStructure(u.kind))
    {
        if (stats.supplyProvided > 0) Text(TextFormat("인구 +%d", stats.supplyProvided), x, y + 28, 16, RAYWHITE);
        if (u.team == TEAM_PLAYER && u.kind != UnitKind::Depot)
            Text("우클릭: 집결 지점 지정", x + 100, y + 28, 16, LIGHTGRAY);
    }
    else
    {
        Text(TextFormat("공격 %d   사거리 %.0f   속도 %.0f", stats.damage, stats.range, stats.speed), x, y + 28, 16,
             RAYWHITE);
        Text(u.carrying > 0 ? TextFormat("%s · 광물 %d", OrderText(u), u.carrying) : OrderText(u), x + 310, y + 28, 16,
             LIGHTGRAY);
    }
}

// 선택 정보 + 명령 버튼
void DrawSelectionPanel(const World& world, const InputState& state)
{
    if (state.selection.units.empty()) return;
    const Rectangle panel = CommandPanelRect();
    DrawPanel(panel);

    int workers = 0, soldiers = 0, buildings = 0, hp = 0, maxHp = 0;
    const Unit* first = nullptr;
    for (UnitHandle h : state.selection.units)
    {
        const Unit* u = Resolve(world, h);
        if (u == nullptr) continue;
        if (first == nullptr) first = u;
        if (IsStructure(u->kind)) ++buildings;
        else if (u->kind == UnitKind::Worker) ++workers;
        else ++soldiers;
        hp    += u->hp;
        maxHp += StatsOf(u->kind).maxHp;
    }
    if (first == nullptr) return;

    if (state.selection.units.size() == 1) DrawUnitInfo(*first, panel);
    else
    {
        Text(TextFormat("선택:  일꾼 %d   병사 %d   건물 %d", workers, soldiers, buildings), panel.x + 12,
             panel.y + 10, 19, GOLD);
        Text(TextFormat("전체 체력 %d%%", maxHp > 0 ? hp * 100 / maxHp : 0), panel.x + 12, panel.y + 38, 16, RAYWHITE);
    }

    if (state.spectator) return;
    const std::vector<UiButton> buttons = CommandButtons(world, state.selection, state.keys);
    for (const UiButton& b : buttons) DrawButton(b, 16);
    for (const UiButton& b : buttons) DrawTooltip(b);
}

void DrawHelp(const InputState& state)
{
    const KeyBindings& k = state.keys;
    struct HelpLine { std::string key; const char* action; };
    auto key = [](int code) { return std::string("[") + KeyName(code) + "]"; };
    std::vector<HelpLine> lines = {
        { "[왼쪽 클릭 / 드래그]", "선택   (Shift: 추가·토글)" },
        { "[오른쪽 클릭]", "이동·공격·채집·집결   (Shift: 경유지)" },
        { key(k.attackMove) + " + [클릭]", "공격 이동" },
        { key(k.stop) + " / " + key(k.hold), "정지 / 위치 고수" },
        { key(k.buildBarracks) + " / " + key(k.buildDepot), "병영 / 보급고 건설 (일꾼)" },
        { key(k.train), "생산 (건물 선택)" },
        { "[Ctrl+1~9] / [1~9]", "그룹 지정 / 선택  (두 번: 화면 이동)" },
        { key(k.panUp) + key(k.panLeft) + key(k.panDown) + key(k.panRight), "화면 이동 (방향키, 가장자리, 휠 줌, 미니맵)" },
        { key(k.speedDown) + " / " + key(k.speedUp), "게임 속도" },
        { key(k.quickSave) + " / " + key(k.quickLoad), "빠른 저장 / 불러오기" },
        { key(k.paths), "경로 표시" },
        { "[Esc]", "취소 / 일시정지" },
    };
    if (state.sandbox) lines.push_back({ key(k.spawn) + " / " + key(k.remove), "병사 100기 생성 / 선택 제거" });

    const Rectangle panel{ 12.0f, 56.0f, 530.0f, lines.size() * 23.0f + 20.0f };
    DrawPanel(panel);
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        Text(lines[i].key.c_str(), 24, 66.0f + i * 23, 16, Color{ 200, 210, 230, 255 });
        Text(lines[i].action, 220, 66.0f + i * 23, 16, RAYWHITE);
    }
}

} // namespace

void LoadRenderAssets()
{
    // 작업 디렉터리와 무관하게 실행 파일 위치 기준으로 찾는다. 글자 목록: ASCII + 한글 2350자
    char* charset = LoadFileText(TextFormat("%sassets/fonts/charset.txt", GetApplicationDirectory()));
    if (charset != nullptr)
    {
        int  count  = 0;
        int* points = LoadCodepoints(charset, &count);
        g_font = LoadFontEx(TextFormat("%sassets/fonts/NanumGothic.ttf", GetApplicationDirectory()),
                            kHudFontBaseSize, points, count);
        UnloadCodepoints(points);
        UnloadFileText(charset);
        // 실패하면 raylib이 기본 폰트를 돌려주므로 글자 수로 확인한다
        g_fontLoaded = IsFontValid(g_font) && g_font.glyphCount == count;
        if (g_fontLoaded) SetTextureFilter(g_font.texture, TEXTURE_FILTER_BILINEAR);
    }
    if (!g_fontLoaded) std::fprintf(stderr, "[rts_starter] Korean HUD font not loaded - text will be unreadable\n");

    g_units     = LoadSprite("units.png");
    g_buildings = LoadSprite("buildings.png");
    g_mine      = LoadSprite("mine.png");
    g_tiles     = LoadSprite("tiles.png");
}

void UnloadRenderAssets()
{
    if (g_fontLoaded) UnloadFont(g_font);
    g_fontLoaded = false;
    for (Texture2D* t : { &g_units, &g_buildings, &g_mine, &g_tiles })
    {
        if (IsTextureValid(*t)) UnloadTexture(*t);
        *t = Texture2D{};
    }
}

void DrawWorld(const World& world, const Camera2D& camera, const InputState& state, RenderCache& cache,
               float alpha)
{
    const int       view  = ViewTeam(state);
    const TileRange range = VisibleTiles(world.map, camera);
    cache.ids.resize(world.units.size(), 0);
    cache.facing.resize(world.units.size(), 0);

    DrawTerrain(world.map, range);

    std::vector<char> selected(world.units.size(), 0);
    for (UnitHandle h : state.selection.units)
    {
        if (Resolve(world, h) != nullptr) selected[h.index] = 1;
    }

    for (std::size_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (u.alive && IsStructure(u.kind) && StructureShown(world, view, u))
            DrawStructure(world, u, selected[i] != 0);
    }
    DrawFog(world, range, view);

    DrawPaths(world, state, alpha);
    DrawMarker(state.marker);

    for (std::size_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (u.alive && !IsStructure(u.kind) && CanSee(world, view, u))
            DrawMobile(world, u, i, cache, alpha, selected[i] != 0);
    }

    // 공격 선 (방금 공격한 유닛)
    for (const Unit& u : world.units)
    {
        if (u.alive && u.attackTick != 0 && world.tick - u.attackTick < 2 && CanSee(world, view, u))
            DrawLineEx(RenderPositionOf(u, alpha), u.attackPoint, 1.5f, Fade(YELLOW, 0.7f));
    }

    DrawPlacementGhost(world, camera, state);
}

void DrawHud(const World& world, const InputState& state, const Camera2D& camera, const SimStats& stats,
             float speed, const char* modeLabel)
{
    // 드래그 박스 (화면 좌표)
    const SelectionInput& drag = state.selectionInput;
    if (drag.dragging)
    {
        const Rectangle box = MakeRectFromPoints(drag.dragStartScreen, drag.dragCurrentScreen);
        if (box.width + box.height >= CLICK_DRAG_THRESHOLD_PX)
        {
            DrawRectangleRec(box, Fade(SKYBLUE, 0.12f));
            DrawRectangleLinesEx(box, 1.5f, Fade(SKYBLUE, 0.9f));
        }
    }

    // 상단 막대
    const int seconds = static_cast<int>(world.tick * FIXED_DT);
    DrawPanel(Rectangle{ 0.0f, 0.0f, static_cast<float>(GetScreenWidth()), 44.0f });
    if (state.sandbox || state.spectator)
    {
        Text(TextFormat("%s   파랑 %d  /  빨강 %d", modeLabel, world.minerals[1], world.minerals[2]), 14, 12, 19, GOLD);
    }
    else
    {
        Text(TextFormat("광물 %d     인구 %d / %d", world.minerals[TEAM_PLAYER], SupplyUsed(world, TEAM_PLAYER),
                        SupplyCap(world, TEAM_PLAYER)), 14, 12, 19, GOLD);
    }
    int units = 0;
    for (const Unit& u : world.units)
    {
        if (u.alive && !IsStructure(u.kind) && CanSee(world, ViewTeam(state), u)) ++units;
    }
    const char* info = TextFormat("%02d:%02d  x%.1f  |  FPS %d  |  Tick %llu  |  Sim %.2f ms (최대 %.2f)  |  "
                                  "유닛 %d  |  %s 도움말", seconds / 60, seconds % 60, speed, GetFPS(),
                                  static_cast<unsigned long long>(world.tick), stats.averageMs, stats.peakMs, units,
                                  KeyName(state.keys.help));
    Text(info, GetScreenWidth() - TextWidth(info, 16) - 14, 14, 16, RAYWHITE);

    const char* hint = state.mode == InputMode::AttackMove ? "공격 이동: 지점을 왼쪽 클릭 (Esc 취소)"
                     : state.mode == InputMode::Place      ? "왼쪽 클릭으로 건물 배치 (Esc 취소)"
                     : (state.messageTime > 0.0f ? state.message : nullptr);
    if (hint != nullptr) Text(hint, (GetScreenWidth() - TextWidth(hint, 20)) / 2, 56, 20, GOLD);

    if (state.showHelp) DrawHelp(state);
    DrawSelectionPanel(world, state);
    if (world.map.Enabled()) DrawMinimap(world, camera, ViewTeam(state));
}

void DrawMenu(MenuKind kind, const char* title, const char* subtitle, bool hasSave, bool hasReplay)
{
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(BLACK, kind == MenuKind::Main ? 0.0f : 0.55f));
    const float cy = GetScreenHeight() * 0.5f;
    Text(title, (GetScreenWidth() - TextWidth(title, 48)) / 2, cy - 200, 48, GOLD);
    Text(subtitle, (GetScreenWidth() - TextWidth(subtitle, 20)) / 2, cy - 136, 20, RAYWHITE);
    for (const UiButton& b : MenuButtons(kind, hasSave, hasReplay)) DrawButton(b, 20);
}

} // namespace rts
