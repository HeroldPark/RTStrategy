// ============================================================================
//  input.cpp - 입력 처리(프레임 단위)와 카메라
// ============================================================================
#include "input/input.h"

#include "core/visibility.h"

#include <algorithm>
#include <cmath>

namespace rts
{

namespace
{

bool IsShiftDown()   { return IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT); }
bool IsControlDown() { return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL); }

bool LessByIndex(UnitHandle a, UnitHandle b) { return a.index < b.index; }

void Prune(const World& world, std::vector<UnitHandle>& handles)
{
    handles.erase(std::remove_if(handles.begin(), handles.end(),
                                 [&](UnitHandle h) { return Resolve(world, h) == nullptr; }),
                  handles.end());
}

// 선택을 유지한 채 추가 (이미 있으면 그대로)
void Add(Selection& selection, UnitHandle handle)
{
    if (selection.Contains(handle)) return;
    selection.units.insert(
        std::lower_bound(selection.units.begin(), selection.units.end(), handle, LessByIndex), handle);
}

void Say(InputState& state, const char* text)
{
    state.message     = text;
    state.messageTime = 2.5f;
    state.cue         = Cue::Error;
}

void Issue(World& world, Command command)
{
    command.team = TEAM_PLAYER;
    EnqueueCommand(world, std::move(command));
}

void Mark(InputState& state, Vector2 where, bool attack)
{
    state.marker.position = where;
    state.marker.timeLeft = MOVE_MARKER_LIFETIME;
    state.marker.attack   = attack;
    state.cue             = Cue::Command;
}

// 선택 중에서 내 개체만 종류별로 나눈 것
struct Owned
{
    std::vector<UnitHandle> mobile, workers, buildings;
};

Owned OwnedSelection(const World& world, const Selection& selection)
{
    Owned owned;
    for (UnitHandle h : selection.units)
    {
        const Unit* u = Resolve(world, h);
        if (u == nullptr || u->team != TEAM_PLAYER) continue;
        if (IsStructure(u->kind)) owned.buildings.push_back(h);
        else owned.mobile.push_back(h);
        if (u->kind == UnitKind::Worker) owned.workers.push_back(h);
    }
    return owned;
}

// 커서 아래의 개체. 유닛(보간 위치)을 건물보다 먼저 고른다.
bool PickAt(const World& world, const Camera2D& camera, Vector2 worldPoint, float alpha, int viewTeam,
            UnitHandle& out)
{
    int   picked     = -1;
    float bestDistSq = 0.0f;
    bool  bestMobile = false;

    for (int i = 0; i < static_cast<int>(world.units.size()); ++i)
    {
        const Unit& u = world.units[i];
        if (!u.alive || !CanSee(world, viewTeam, u)) continue;

        const bool    mobile    = !IsStructure(u.kind);
        const Vector2 renderPos = mobile ? RenderPositionOf(u, alpha) : u.position;
        // 화면에서 ±CLICK_PADDING_PX 만큼의 여유를 주기 위해 줌으로 나눈 월드 반경 사용
        const bool hit = mobile
            ? CheckCollisionPointCircle(worldPoint, renderPos, u.radius + CLICK_PADDING_PX / camera.zoom)
            : CheckCollisionPointRec(worldPoint, FootprintOf(u));
        if (!hit) continue;

        const float d = LengthSq(Vec2Sub(worldPoint, renderPos));
        if (picked < 0 || (mobile && !bestMobile) || (mobile == bestMobile && d < bestDistSq))
        {
            picked     = i;
            bestDistSq = d;
            bestMobile = mobile;
        }
    }
    if (picked < 0) return false;
    out = HandleOf(world, static_cast<std::uint32_t>(picked));
    return true;
}

// 드래그 박스: 내 유닛 -> 내 건물 -> 그 밖의 개체 하나 순으로 고른다
void SelectBox(const World& world, Rectangle box, InputState& state, float alpha, bool additive)
{
    std::vector<UnitHandle> units, buildings, others;
    for (std::uint32_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (!u.alive || !CanSee(world, ViewTeam(state), u)) continue;

        const bool hit = IsStructure(u.kind) ? CheckCollisionRecs(box, FootprintOf(u))
                                             : CheckCollisionCircleRec(RenderPositionOf(u, alpha), u.radius, box);
        if (!hit) continue;

        if (u.team != TEAM_PLAYER || state.spectator) others.push_back(HandleOf(world, i));
        else if (IsStructure(u.kind)) buildings.push_back(HandleOf(world, i));
        else units.push_back(HandleOf(world, i));
    }

    if (!additive) state.selection.units.clear();
    if (state.spectator)
    {
        for (UnitHandle h : others) Add(state.selection, h);
        return;
    }
    for (UnitHandle h : (units.empty() ? buildings : units)) Add(state.selection, h);
    if (state.selection.units.empty() && !others.empty()) Add(state.selection, others.front());
}

void UpdateSelection(const World& world, const Camera2D& camera, InputState& state, float alpha)
{
    SelectionInput& input = state.selectionInput;
    if (!input.dragging) return;

    const Vector2 mouseScreen = GetMousePosition();
    input.dragCurrentScreen   = mouseScreen;
    if (!IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) return;

    input.dragging = false;

    // Shift를 누르고 있으면 기존 선택을 유지한 채 추가/토글한다.
    const bool  additive = IsShiftDown();
    const float dx       = input.dragCurrentScreen.x - input.dragStartScreen.x;
    const float dy       = input.dragCurrentScreen.y - input.dragStartScreen.y;

    if (dx * dx + dy * dy < CLICK_DRAG_THRESHOLD_PX * CLICK_DRAG_THRESHOLD_PX)
    {
        UnitHandle handle;
        if (!PickAt(world, camera, GetScreenToWorld2D(mouseScreen, camera), alpha, ViewTeam(state), handle))
        {
            if (!additive) state.selection.units.clear(); // 빈 땅 클릭: 선택 해제
        }
        else if (!additive)
        {
            state.selection.units.assign(1, handle);
        }
        else if (state.selection.Contains(handle))
        {
            state.selection.units.erase(
                std::find(state.selection.units.begin(), state.selection.units.end(), handle));
        }
        else
        {
            Add(state.selection, handle);
        }
    }
    else
    {
        // 화면의 두 모서리를 각각 월드 좌표로 변환한 뒤 정규화된 월드 사각형을 만든다.
        const Rectangle worldBox = MakeRectFromPoints(GetScreenToWorld2D(input.dragStartScreen, camera),
                                                      GetScreenToWorld2D(input.dragCurrentScreen, camera));
        SelectBox(world, worldBox, state, alpha, additive);
    }
}

void UpdateControlGroups(const World& world, Camera2D& camera, InputState& state, float alpha)
{
    ControlGroups& groups = state.groups;
    for (int n = 0; n < static_cast<int>(groups.groups.size()); ++n)
    {
        if (!IsKeyPressed(KEY_ONE + n)) continue;

        std::vector<UnitHandle>& group = groups.groups[n];
        if (IsControlDown())
        {
            const Owned owned = OwnedSelection(world, state.selection);
            group = owned.mobile.empty() ? owned.buildings : owned.mobile;
            groups.lastRecalled = -1;
            continue;
        }

        Prune(world, group);
        if (group.empty()) continue; // 빈 그룹은 현재 선택을 건드리지 않는다

        state.selection.units = group;

        const double now = GetTime();
        if (groups.lastRecalled == n && now - groups.lastTime <= DOUBLE_TAP_TIME)
        {
            Vector2 sum{ 0.0f, 0.0f };
            for (UnitHandle h : group)
            {
                const Vector2 p = RenderPositionOf(*Resolve(world, h), alpha);
                sum.x += p.x;
                sum.y += p.y;
            }
            camera.target = Vector2{ sum.x / group.size(), sum.y / group.size() };
        }
        groups.lastRecalled = n;
        groups.lastTime     = now;
    }
}

void StartPlacing(const World& world, InputState& state, UnitKind kind)
{
    if (OwnedSelection(world, state.selection).workers.empty()) return;
    if (world.minerals[TEAM_PLAYER] < StatsOf(kind).cost) { Say(state, "광물이 부족합니다"); return; }
    state.mode    = InputMode::Place;
    state.placing = kind;
}

// 선택한 건물 중 대기열이 가장 짧은 곳에서 생산
void Train(World& world, InputState& state, UnitKind kind)
{
    const UnitKind where = (kind == UnitKind::Worker) ? UnitKind::Base : UnitKind::Barracks;
    UnitHandle     best;
    std::size_t    bestQueue = 0;
    bool           found     = false;
    for (UnitHandle h : OwnedSelection(world, state.selection).buildings)
    {
        const Unit* b = Resolve(world, h);
        if (b->kind != where || !b->complete) continue;
        if (!found || b->queue.size() < bestQueue) { best = h; bestQueue = b->queue.size(); found = true; }
    }
    if (!found) return;

    if (const char* error = TrainError(world, best, kind)) Say(state, error);
    else
    {
        Issue(world, Command::Train(best, kind));
        state.cue = Cue::Click;
    }
}

void DoAction(World& world, InputState& state, UiAction action)
{
    const Owned owned = OwnedSelection(world, state.selection);
    state.cue = Cue::Click;
    switch (action)
    {
    case UiAction::TrainWorker:   Train(world, state, UnitKind::Worker); break;
    case UiAction::TrainSoldier:  Train(world, state, UnitKind::Soldier); break;
    case UiAction::BuildBarracks: StartPlacing(world, state, UnitKind::Barracks); break;
    case UiAction::BuildDepot:    StartPlacing(world, state, UnitKind::Depot); break;
    case UiAction::AttackMove:
        if (!owned.mobile.empty()) state.mode = InputMode::AttackMove;
        break;
    case UiAction::Stop:
        if (!owned.mobile.empty()) Issue(world, Command::Stop(owned.mobile));
        break;
    case UiAction::Hold:
        if (!owned.mobile.empty()) Issue(world, Command::Hold(owned.mobile));
        break;
    default: break;
    }
}

void PlaceBuilding(World& world, InputState& state, Vector2 where)
{
    if (const char* error = BuildError(world, TEAM_PLAYER, state.placing, where))
    {
        Say(state, error);
        return;
    }
    // 선택한 일꾼 중 가장 가까운 한 명만 보낸다
    const Owned owned = OwnedSelection(world, state.selection);
    UnitHandle  best;
    float       bestDist = -1.0f;
    for (UnitHandle h : owned.workers)
    {
        const float d = LengthSq(Vec2Sub(Resolve(world, h)->position, where));
        if (bestDist < 0.0f || d < bestDist) { best = h; bestDist = d; }
    }
    if (bestDist >= 0.0f)
    {
        Issue(world, Command::Build({ best }, state.placing, where));
        state.cue = Cue::Command;
    }
    state.mode = InputMode::Normal;
}

// 우클릭: 커서 아래 대상에 따라 공격 / 채집 / 건설 재개 / 이동 / 집결 지점
void ContextCommand(World& world, InputState& state, Vector2 where, const Unit* target, UnitHandle handle)
{
    const Owned owned  = OwnedSelection(world, state.selection);
    const bool  queued = IsShiftDown();

    if (owned.mobile.empty())
    {
        if (!owned.buildings.empty())
        {
            Issue(world, Command::Rally(owned.buildings, where));
            Mark(state, where, false);
        }
        return;
    }

    const bool enemy = target != nullptr && target->team == TEAM_ENEMY;
    if (enemy)
    {
        Issue(world, Command::Attack(owned.mobile, handle));
    }
    else if (target != nullptr && !owned.workers.empty() &&
             (target->kind == UnitKind::Mine ||
              (IsStructure(target->kind) && target->team == TEAM_PLAYER && !target->complete)))
    {
        Issue(world, target->kind == UnitKind::Mine ? Command::Gather(owned.workers, handle)
                                                    : Command::Resume(owned.workers, handle));
        std::vector<UnitHandle> rest;
        for (UnitHandle h : owned.mobile)
        {
            if (Resolve(world, h)->kind != UnitKind::Worker) rest.push_back(h);
        }
        if (!rest.empty()) Issue(world, Command::Move(rest, where, queued));
    }
    else
    {
        Issue(world, Command::Move(owned.mobile, where, queued));
    }
    Mark(state, where, enemy);
}

} // namespace

bool Selection::Contains(UnitHandle handle) const
{
    const auto it = std::lower_bound(units.begin(), units.end(), handle, LessByIndex);
    return it != units.end() && *it == handle;
}

bool CancelMode(InputState& state)
{
    if (state.mode == InputMode::Normal) return false;
    state.mode = InputMode::Normal;
    return true;
}

Camera2D CreateCamera()
{
    Camera2D camera{};
    camera.target   = Vector2{ 0.0f, 0.0f };
    camera.offset   = Vector2{ GetScreenWidth() * 0.5f, GetScreenHeight() * 0.5f };
    camera.rotation = 0.0f;
    camera.zoom     = 1.0f;
    return camera;
}

void UpdateCameraInput(Camera2D& camera, const TileMap& map, const KeyBindings& keys, float frameTime)
{
    // 창 크기가 바뀌어도 월드 원점이 항상 화면 중앙에 오도록 offset을 화면 절반으로 유지한다.
    camera.offset = Vector2{ GetScreenWidth() * 0.5f, GetScreenHeight() * 0.5f };

    Vector2 pan{ 0.0f, 0.0f };
    if (IsKeyDown(keys.panLeft) || IsKeyDown(KEY_LEFT))  pan.x -= 1.0f;
    if (IsKeyDown(keys.panRight) || IsKeyDown(KEY_RIGHT)) pan.x += 1.0f;
    if (IsKeyDown(keys.panUp) || IsKeyDown(KEY_UP))    pan.y -= 1.0f;
    if (IsKeyDown(keys.panDown) || IsKeyDown(KEY_DOWN))  pan.y += 1.0f;

    // 화면 가장자리 스크롤 (창이 포커스이고 커서가 창 안일 때)
    if (IsWindowFocused() && IsCursorOnScreen())
    {
        const Vector2 m = GetMousePosition();
        if (m.x <= EDGE_SCROLL_PX) pan.x -= 1.0f;
        if (m.x >= GetScreenWidth() - 1 - EDGE_SCROLL_PX) pan.x += 1.0f;
        if (m.y <= EDGE_SCROLL_PX) pan.y -= 1.0f;
        if (m.y >= GetScreenHeight() - 1 - EDGE_SCROLL_PX) pan.y += 1.0f;
    }

    const float panLength = std::sqrt(LengthSq(pan));
    if (panLength > 0.0f)
    {
        // 화면 기준 이동 속도가 일정하도록 줌으로 나눈다 (줌아웃 상태일수록 더 멀리 이동).
        const float speed = CAMERA_PAN_SPEED / camera.zoom / panLength;
        camera.target.x += pan.x * speed * frameTime;
        camera.target.y += pan.y * speed * frameTime;
    }

    // --- 마우스 휠 줌: 커서 아래의 월드 좌표가 그대로 남도록 target을 보정 ---
    const float wheel = GetMouseWheelMove();
    if (wheel != 0.0f)
    {
        const Vector2 mouseScreen = GetMousePosition();
        const Vector2 worldBefore = GetScreenToWorld2D(mouseScreen, camera);

        camera.zoom = ClampF(camera.zoom * std::pow(ZOOM_STEP, wheel), CAMERA_MIN_ZOOM, CAMERA_MAX_ZOOM);

        const Vector2 worldAfter = GetScreenToWorld2D(mouseScreen, camera);
        camera.target.x += worldBefore.x - worldAfter.x;
        camera.target.y += worldBefore.y - worldAfter.y;
    }

    if (map.Enabled())
    {
        camera.target.x = ClampF(camera.target.x, map.Min().x, map.Max().x);
        camera.target.y = ClampF(camera.target.y, map.Min().y, map.Max().y);
    }
}

void UpdateGameInput(World& world, Camera2D& camera, InputState& state, float alpha, float frameTime)
{
    Prune(world, state.selection.units);
    // 안개 속으로 사라진 적은 선택에서 뺀다
    state.selection.units.erase(std::remove_if(state.selection.units.begin(), state.selection.units.end(),
                                               [&](UnitHandle h) { return !CanSee(world, ViewTeam(state), *Resolve(world, h)); }),
                                state.selection.units.end());
    state.marker.timeLeft = std::fmax(0.0f, state.marker.timeLeft - frameTime);
    state.messageTime     = std::fmax(0.0f, state.messageTime - frameTime);

    if (IsKeyPressed(state.keys.help)) state.showHelp = !state.showHelp;
    if (IsKeyPressed(state.keys.paths)) state.showPaths = !state.showPaths;

    const Vector2 mouse      = GetMousePosition();
    const Vector2 worldMouse = GetScreenToWorld2D(mouse, camera);

    UpdateControlGroups(world, camera, state, alpha);

    // --- 단축키 ---
    if (!state.spectator)
    {
        const Owned owned = OwnedSelection(world, state.selection);
        if (IsKeyPressed(state.keys.attackMove)) DoAction(world, state, UiAction::AttackMove);
        if (IsKeyPressed(state.keys.stop)) DoAction(world, state, UiAction::Stop);
        if (IsKeyPressed(state.keys.hold)) DoAction(world, state, UiAction::Hold);
        if (IsKeyPressed(state.keys.buildBarracks)) DoAction(world, state, UiAction::BuildBarracks);
        if (IsKeyPressed(state.keys.buildDepot)) DoAction(world, state, UiAction::BuildDepot);
        if (IsKeyPressed(state.keys.train) && !owned.buildings.empty() && owned.mobile.empty())
        {
            const bool base = Resolve(world, owned.buildings.front())->kind == UnitKind::Base;
            DoAction(world, state, base ? UiAction::TrainWorker : UiAction::TrainSoldier);
        }
        if (state.sandbox)
        {
            if (IsKeyPressed(state.keys.spawn)) Issue(world, Command::Spawn(worldMouse, DEBUG_SPAWN_COUNT));
            if (IsKeyPressed(state.keys.remove)) Issue(world, Command::Remove(state.selection.units));
        }
    }

    // --- 왼쪽 버튼: 버튼 -> 공격 이동 -> 미니맵 -> 배치 -> 드래그 선택 ---
    const bool hasMap      = world.map.Enabled();
    const bool overMinimap = hasMap && CheckCollisionPointRec(mouse, MinimapRect(world.map));
    const std::vector<UiButton> buttons =
        state.spectator ? std::vector<UiButton>{} : CommandButtons(world, state.selection, state.keys);
    const bool overPanel = !state.selection.units.empty() && CheckCollisionPointRec(mouse, CommandPanelRect());

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        const UiButton* clicked = nullptr;
        for (const UiButton& b : buttons)
        {
            if (CheckCollisionPointRec(mouse, b.rect)) clicked = &b;
        }

        if (clicked != nullptr) DoAction(world, state, clicked->action);
        else if (state.mode == InputMode::AttackMove && (overMinimap || !overPanel))
        {
            // 맵과 미니맵 어느 쪽을 클릭해도 그 지점으로 공격 이동
            const Vector2 where = overMinimap ? MinimapToWorld(world.map, mouse) : worldMouse;
            const Owned   owned = OwnedSelection(world, state.selection);
            if (!owned.mobile.empty())
            {
                Issue(world, Command::AttackMove(owned.mobile, where, IsShiftDown()));
                Mark(state, where, true);
            }
            state.mode = InputMode::Normal;
        }
        else if (overMinimap) state.minimapDrag = true;
        else if (overPanel) { }
        else if (state.mode == InputMode::Place) PlaceBuilding(world, state, worldMouse);
        else
        {
            state.selectionInput.dragging          = true;
            state.selectionInput.dragStartScreen   = mouse;
            state.selectionInput.dragCurrentScreen = mouse;
        }
    }

    if (state.minimapDrag)
    {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) camera.target = MinimapToWorld(world.map, mouse);
        else state.minimapDrag = false;
    }

    UpdateSelection(world, camera, state, alpha);

    // --- 오른쪽 버튼 ---
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && !CancelMode(state) && !state.spectator && !overPanel)
    {
        if (overMinimap)
        {
            ContextCommand(world, state, MinimapToWorld(world.map, mouse), nullptr, UnitHandle{});
        }
        else
        {
            UnitHandle handle;
            const bool hit = PickAt(world, camera, worldMouse, alpha, ViewTeam(state), handle);
            ContextCommand(world, state, worldMouse, hit ? Resolve(world, handle) : nullptr, handle);
        }
    }
}

} // namespace rts
