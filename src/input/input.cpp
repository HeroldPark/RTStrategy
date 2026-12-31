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

constexpr float YAW_PER_PIXEL   = 0.25f;  // 가운데 버튼 드래그 1픽셀당 회전 각도
constexpr float RAY_MARCH_STEP  = TILE_SIZE;        // 지형 교차를 찾을 때의 행진 간격
constexpr int   RAY_BISECTIONS  = 18;               // 찾은 구간을 다듬는 이분 탐색 횟수

// --- 카메라 기준 방향 (지상 평면) ---
// yaw == 0이면 카메라가 -y 쪽을 바라본다: 화면 오른쪽 = +x, 화면 위 = -y 로
// 2D 시절(그리고 미니맵)과 같은 방향 감각을 유지한다.
Vector2 CameraForward(float yawDeg)
{
    const float y = yawDeg * DEG2RAD;
    return Vector2{ -std::sin(y), -std::cos(y) };
}

// forward를 화면 오른쪽으로 90도 돌린 방향 (ToRay의 축 교환까지 고려한 결과)
Vector2 CameraRight(float yawDeg)
{
    const Vector2 f = CameraForward(yawDeg);
    return Vector2{ -f.y, f.x };
}

// 카메라에서 point까지의 거리에서 월드 1단위가 몇 픽셀로 보이는지 (원근 축소율)
float PixelsPerUnit(const Camera3D& cam, Vector3 point)
{
    const Vector3 eye  = FromRay(cam.position);
    const float   dist = std::sqrt(LengthSq(Vec3Sub(point, eye)));
    const float   half = (GetScreenHeight() * 0.5f) / std::tan(cam.fovy * 0.5f * DEG2RAD);
    return half / std::fmax(dist, 1.0f);
}

// 시뮬레이션 좌표를 화면 좌표로. 카메라 뒤쪽이면 false (GetWorldToScreen이 뒤집힌 값을 주기 때문).
bool ProjectToScreen(const Camera3D& cam, Vector3 point, Vector2& out)
{
    const Vector3 eye     = FromRay(cam.position);
    const Vector3 forward = Vec3Sub(FromRay(cam.target), eye);
    const Vector3 rel     = Vec3Sub(point, eye);
    if (forward.x * rel.x + forward.y * rel.y + forward.z * rel.z <= 0.0f) return false;
    out = GetWorldToScreen(ToRay(point), cam);
    return true;
}

// 건물 바닥 사각형을 화면에 투영한 경계 사각형 (네 꼭짓점 중 하나라도 뒤에 있으면 false)
bool FootprintScreenRect(const Camera3D& cam, const Unit& u, Rectangle& out)
{
    const Rectangle r = FootprintOf(u);
    const Vector2   corners[4] = { Vector2{ r.x, r.y },
                                   Vector2{ r.x + r.width, r.y },
                                   Vector2{ r.x + r.width, r.y + r.height },
                                   Vector2{ r.x, r.y + r.height } };
    Vector2 lo{ 0.0f, 0.0f }, hi{ 0.0f, 0.0f };
    for (int i = 0; i < 4; ++i)
    {
        Vector2 screen;
        if (!ProjectToScreen(cam, XYZ(corners[i], u.position.z), screen)) return false;
        if (i == 0) { lo = hi = screen; continue; }
        lo.x = std::fmin(lo.x, screen.x);
        lo.y = std::fmin(lo.y, screen.y);
        hi.x = std::fmax(hi.x, screen.x);
        hi.y = std::fmax(hi.y, screen.y);
    }
    out = Rectangle{ lo.x, lo.y, hi.x - lo.x, hi.y - lo.y };
    return true;
}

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
// 3D에서는 월드 반경으로 판정하면 거리에 따라 클릭 범위가 달라지므로, 개체를 화면에 투영해
// 커서와의 "화면 픽셀" 거리로 판정한다 (여유 CLICK_PADDING_PX).
bool PickAt(const World& world, const Camera3D& cam, Vector2 mouse, float alpha, int viewTeam, UnitHandle& out)
{
    int   picked     = -1;
    float bestDistSq = 0.0f;
    bool  bestMobile = false;

    for (int i = 0; i < static_cast<int>(world.units.size()); ++i)
    {
        const Unit& u = world.units[i];
        if (!u.alive || !CanSee(world, viewTeam, u)) continue;
        if (u.kind == UnitKind::Drone) continue; // 드론은 모함의 일부라 따로 고를 수 없다

        const bool    mobile    = !IsStructure(u.kind);
        const Vector3 renderPos = mobile ? RenderPositionOf(u, alpha) : u.position;
        Vector2       screen;
        if (!ProjectToScreen(cam, renderPos, screen)) continue;

        bool hit = false;
        if (mobile)
        {
            const float r = u.radius * PixelsPerUnit(cam, renderPos) + CLICK_PADDING_PX;
            hit = LengthSq(Vec2Sub(mouse, screen)) <= r * r;
        }
        else
        {
            Rectangle box;
            if (!FootprintScreenRect(cam, u, box)) continue;
            box.x -= CLICK_PADDING_PX;
            box.y -= CLICK_PADDING_PX;
            box.width += CLICK_PADDING_PX * 2.0f;
            box.height += CLICK_PADDING_PX * 2.0f;
            hit = CheckCollisionPointRec(mouse, box);
        }
        if (!hit) continue;

        const float d = LengthSq(Vec2Sub(mouse, screen));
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

// 드래그 박스(화면 좌표): 내 유닛 -> 내 건물 -> 그 밖의 개체 하나 순으로 고른다
void SelectBox(const World& world, const Camera3D& cam, Rectangle box, InputState& state, float alpha,
               bool additive)
{
    std::vector<UnitHandle> units, buildings, others;
    for (std::uint32_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (!u.alive || !CanSee(world, ViewTeam(state), u)) continue;
        if (u.kind == UnitKind::Drone) continue; // 드론은 모함의 일부라 따로 고를 수 없다

        // 개체를 화면에 투영해 화면 사각형과 겹치는지 본다 (그림과 같은 투영을 쓰므로 눈에 보이는 대로).
        bool hit = false;
        if (IsStructure(u.kind))
        {
            Rectangle footprint;
            if (!FootprintScreenRect(cam, u, footprint)) continue;
            hit = CheckCollisionRecs(box, footprint);
        }
        else
        {
            const Vector3 renderPos = RenderPositionOf(u, alpha);
            Vector2       screen;
            if (!ProjectToScreen(cam, renderPos, screen)) continue;
            hit = CheckCollisionCircleRec(screen, u.radius * PixelsPerUnit(cam, renderPos), box);
        }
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

void UpdateSelection(const World& world, const Camera3D& cam, InputState& state, float alpha)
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
        if (!PickAt(world, cam, mouseScreen, alpha, ViewTeam(state), handle))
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
        // 드래그 박스는 화면 좌표 그대로 쓰고, 개체 쪽을 화면에 투영해 판정한다.
        SelectBox(world, cam, MakeRectFromPoints(input.dragStartScreen, input.dragCurrentScreen), state, alpha,
                  additive);
    }
}

void UpdateControlGroups(const World& world, RtsCamera& camera, InputState& state, float alpha)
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
                const Vector2 p = XY(RenderPositionOf(*Resolve(world, h), alpha));
                sum.x += p.x;
                sum.y += p.y;
            }
            camera.focus = Vector2{ sum.x / group.size(), sum.y / group.size() };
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
    const UnitKind where = kind == UnitKind::Worker  ? UnitKind::Base
                         : kind == UnitKind::Fighter ? UnitKind::Airfield
                         : kind == UnitKind::Carrier ? UnitKind::Airfield
                         : kind == UnitKind::Drone   ? UnitKind::Carrier
                                                     : UnitKind::Barracks;
    UnitHandle     best;
    std::size_t    bestQueue = 0;
    bool           found     = false;
    const Owned    owned     = OwnedSelection(world, state.selection);
    // 모함은 움직이는 유닛이라 buildings가 아니라 mobile에 들어 있다
    const std::vector<UnitHandle>& from = (where == UnitKind::Carrier) ? owned.mobile : owned.buildings;
    for (UnitHandle h : from)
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
    case UiAction::TrainMarine:   Train(world, state, UnitKind::Marine); break;
    case UiAction::TrainFighter:  Train(world, state, UnitKind::Fighter); break;
    case UiAction::TrainCarrier:  Train(world, state, UnitKind::Carrier); break;
    case UiAction::TrainDrone:    Train(world, state, UnitKind::Drone); break;
    case UiAction::BuildBarracks: StartPlacing(world, state, UnitKind::Barracks); break;
    case UiAction::BuildAirfield: StartPlacing(world, state, UnitKind::Airfield); break;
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
    case UiAction::Patrol:
        if (!owned.mobile.empty()) state.mode = InputMode::Patrol;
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
        const float d = LengthSq(Vec2Sub(XY(Resolve(world, h)->position), where));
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
        // 공중을 못 치는 유닛만 골라 놓고 공중을 찍으면 아무 일도 일어나지 않는다.
        // 왜 안 되는지 알려 준다 (대공은 해병·전투기·드론만 된다).
        if (IsFlying(target->kind))
        {
            const bool anyAntiAir = std::any_of(owned.mobile.begin(), owned.mobile.end(), [&](UnitHandle h) {
                return CanHitAir(Resolve(world, h)->kind);
            });
            if (!anyAntiAir)
            {
                Say(state, "공중을 칠 수 없습니다 (해병·전투기)");
                return;
            }
        }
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

RtsCamera CreateCamera()
{
    return RtsCamera{};
}

Camera3D ToCamera3D(const RtsCamera& camera, const TileMap& map)
{
    // 초점은 지형 위의 한 점. 눈은 거기서 pitch만큼 올라간 뒤 바라보는 방향의 반대쪽으로 물러난 자리.
    const Vector3 focus = XYZ(camera.focus, map.Enabled() ? map.HeightAt(camera.focus) : 0.0f);
    const float   pitch = ClampF(camera.pitch, 5.0f, 89.9f) * DEG2RAD;
    const Vector2 ahead = CameraForward(camera.yaw);
    const float   back  = std::cos(pitch) * camera.distance;
    const Vector3 eye{ focus.x - ahead.x * back, focus.y - ahead.y * back,
                       focus.z + std::sin(pitch) * camera.distance };

    Camera3D out{};
    out.position   = ToRay(eye);   // 시뮬(z-up) -> raylib(y-up)은 반드시 이 경계에서만
    out.target     = ToRay(focus);
    out.up         = Vector3{ 0.0f, 1.0f, 0.0f };
    out.fovy       = CAMERA_FOV_DEG;
    out.projection = CAMERA_PERSPECTIVE;
    return out;
}

bool ScreenRayToGround(const RtsCamera& camera, const TileMap& map, Vector2 screen, Vector2& out)
{
    const Camera3D cam    = ToCamera3D(camera, map);
    const Ray      ray    = GetScreenToWorldRay(screen, cam);
    const Vector3  origin = FromRay(ray.position);
    const Vector3  dir    = FromRay(ray.direction);

    if (!map.Enabled())
    {
        // 맵이 없으면 지형도 없다: z = 0 평면과 교차
        if (dir.z > -1.0e-5f) return false;
        const float t = -origin.z / dir.z;
        if (t <= 0.0f) return false;
        out = XY(Vec3Add(origin, Vec3Scale(dir, t)));
        return true;
    }

    // 지형은 높이가 있는 연속면이라 평면 교차로는 맞지 않는다. 광선을 따라 행진하며
    // 높이장 아래로 내려가는 구간을 찾고(ray marching), 그 구간을 이분 탐색으로 다듬는다.
    const auto gap = [&](float t) {
        const Vector3 p = Vec3Add(origin, Vec3Scale(dir, t));
        return p.z - map.HeightAt(XY(p));
    };

    const float maxT  = CAMERA_MAX_DIST * 3.0f;
    float       lo    = 0.0f; // 지면 위였던 마지막 지점
    float       hi    = 0.0f; // 지면 아래로 내려간 첫 지점
    bool        above = false; // 절벽 옆에서 최대로 줌인하면 눈이 지면 아래일 수 있다
    bool        found = false;
    for (float t = 0.0f; t <= maxT; t += RAY_MARCH_STEP)
    {
        if (gap(t) > 0.0f)
        {
            lo    = t;
            above = true;
            continue;
        }
        if (!above) continue; // 아직 지면 위로 나온 적이 없으면 교차로 치지 않는다
        hi    = t;
        found = true;
        break;
    }
    if (!found) return false;

    for (int i = 0; i < RAY_BISECTIONS; ++i)
    {
        const float mid = (lo + hi) * 0.5f;
        if (gap(mid) <= 0.0f) hi = mid;
        else lo = mid;
    }

    const Vector2 ground = XY(Vec3Add(origin, Vec3Scale(dir, hi)));
    if (ground.x < map.Min().x || ground.y < map.Min().y || ground.x > map.Max().x || ground.y > map.Max().y)
    {
        return false; // 맵 밖
    }
    out = ground;
    return true;
}

void UpdateCameraInput(RtsCamera& camera, const TileMap& map, const KeyBindings& keys, float frameTime)
{
    // --- 수평 회전: 키 또는 가운데 버튼 드래그 ---
    float turn = 0.0f;
    if (IsKeyDown(keys.rotateLeft)) turn -= 1.0f;
    if (IsKeyDown(keys.rotateRight)) turn += 1.0f;
    camera.yaw += turn * CAMERA_YAW_SPEED * frameTime;
    if (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) camera.yaw += GetMouseDelta().x * YAW_PER_PIXEL;
    camera.yaw = std::fmod(camera.yaw, 360.0f);

    Vector2 pan{ 0.0f, 0.0f }; // x = 화면 오른쪽, y = 화면 아래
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
        // 화면 기준 이동량이 일정하도록 거리(줌)에 비례시킨다 (멀리서 볼수록 더 멀리 이동).
        // 이동 방향은 yaw를 따라 돌아간다: 화면 "위"는 언제나 카메라가 보고 있는 앞쪽.
        const Vector2 ahead = CameraForward(camera.yaw);
        const Vector2 right = CameraRight(camera.yaw);
        const float   speed = CAMERA_PAN_SPEED * (camera.distance / CAMERA_START_DIST) / panLength * frameTime;
        camera.focus.x += (right.x * pan.x - ahead.x * pan.y) * speed;
        camera.focus.y += (right.y * pan.x - ahead.y * pan.y) * speed;
    }

    // --- 마우스 휠 줌: 커서 아래의 지상 좌표가 그대로 남도록 focus를 보정 ---
    const float wheel = GetMouseWheelMove();
    if (wheel != 0.0f)
    {
        const Vector2 mouseScreen = GetMousePosition();
        Vector2       before{ 0.0f, 0.0f };
        const bool    hadGround = ScreenRayToGround(camera, map, mouseScreen, before);

        camera.distance =
            ClampF(camera.distance * std::pow(ZOOM_STEP, -wheel), CAMERA_MIN_DIST, CAMERA_MAX_DIST);

        Vector2 after{ 0.0f, 0.0f };
        if (hadGround && ScreenRayToGround(camera, map, mouseScreen, after))
        {
            camera.focus.x += before.x - after.x;
            camera.focus.y += before.y - after.y;
        }
    }

    if (map.Enabled())
    {
        camera.focus.x = ClampF(camera.focus.x, map.Min().x, map.Max().x);
        camera.focus.y = ClampF(camera.focus.y, map.Min().y, map.Max().y);
    }
}

void UpdateGameInput(World& world, RtsCamera& camera, InputState& state, float alpha, float frameTime)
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

    // 마우스가 월드에 닿는 모든 경로는 여기서 한 번 구한 지상 좌표를 쓴다.
    // (지형과 만나지 않으면 onGround == false: 월드를 가리키는 입력은 무시한다)
    const Vector2 mouse = GetMousePosition();
    const Camera3D cam  = ToCamera3D(camera, world.map);
    Vector2        worldMouse{ 0.0f, 0.0f };
    const bool     onGround = ScreenRayToGround(camera, world.map, mouse, worldMouse);

    UpdateControlGroups(world, camera, state, alpha);

    // --- 단축키 ---
    if (!state.spectator)
    {
        const Owned owned = OwnedSelection(world, state.selection);
        if (IsKeyPressed(state.keys.attackMove)) DoAction(world, state, UiAction::AttackMove);
        if (IsKeyPressed(state.keys.stop)) DoAction(world, state, UiAction::Stop);
        if (IsKeyPressed(state.keys.hold)) DoAction(world, state, UiAction::Hold);
        if (IsKeyPressed(state.keys.patrol)) DoAction(world, state, UiAction::Patrol);
        if (IsKeyPressed(state.keys.buildBarracks)) DoAction(world, state, UiAction::BuildBarracks);
        if (IsKeyPressed(state.keys.buildDepot)) DoAction(world, state, UiAction::BuildDepot);
        if (IsKeyPressed(state.keys.buildAirfield)) DoAction(world, state, UiAction::BuildAirfield);
        // 모함을 고르고 있으면 Q는 드론 생산 (모함은 움직이는 유닛이다)
        const bool hasCarrier = std::any_of(owned.mobile.begin(), owned.mobile.end(), [&](UnitHandle h) {
            return Resolve(world, h)->kind == UnitKind::Carrier;
        });
        if (IsKeyPressed(state.keys.train) && hasCarrier) DoAction(world, state, UiAction::TrainDrone);
        else if (!owned.buildings.empty() && owned.mobile.empty())
        {
            const UnitKind building = Resolve(world, owned.buildings.front())->kind;
            if (IsKeyPressed(state.keys.train))
            {
                switch (building)
                {
                case UnitKind::Base:     DoAction(world, state, UiAction::TrainWorker); break;
                case UnitKind::Airfield: DoAction(world, state, UiAction::TrainFighter); break;
                default:                 DoAction(world, state, UiAction::TrainSoldier); break;
                }
            }
            // 두 번째 생산 키 (병영: 해병, 공항: 항공모함)
            if (IsKeyPressed(state.keys.train2))
            {
                if (building == UnitKind::Barracks) DoAction(world, state, UiAction::TrainMarine);
                else if (building == UnitKind::Airfield) DoAction(world, state, UiAction::TrainCarrier);
            }
        }
        if (state.sandbox)
        {
            if (IsKeyPressed(state.keys.spawn) && onGround)
            {
                Issue(world, Command::Spawn(worldMouse, DEBUG_SPAWN_COUNT));
            }
            if (IsKeyPressed(state.keys.remove)) Issue(world, Command::Remove(state.selection.units));
        }
    }

    // --- 왼쪽 버튼: 버튼 -> 공격 이동 -> 미니맵 -> 배치 -> 드래그 선택 ---
    const bool hasMap      = world.map.Enabled();
    const bool overMinimap = hasMap && CheckCollisionPointRec(mouse, MinimapRect(world.map));
    const std::vector<UiButton> buttons =
        state.spectator ? std::vector<UiButton>{} : CommandButtons(world, state.selection, state.keys, state.language);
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
            // (지형을 가리키지 않은 클릭은 무시하고 모드를 유지한다)
            const bool    valid = overMinimap || onGround;
            const Vector2 where = overMinimap ? MinimapToWorld(world.map, mouse) : worldMouse;
            const Owned   owned = OwnedSelection(world, state.selection);
            if (valid && !owned.mobile.empty())
            {
                Issue(world, Command::AttackMove(owned.mobile, where, IsShiftDown()));
                Mark(state, where, true);
            }
            if (valid) state.mode = InputMode::Normal;
        }
        else if (state.mode == InputMode::Patrol && (overMinimap || !overPanel))
        {
            // 클릭한 지점과 지금 자리를 왕복하는 순찰을 건다
            const bool    valid = overMinimap || onGround;
            const Vector2 where = overMinimap ? MinimapToWorld(world.map, mouse) : worldMouse;
            const Owned   owned = OwnedSelection(world, state.selection);
            if (valid && !owned.mobile.empty())
            {
                Issue(world, Command::Patrol(owned.mobile, where));
                Mark(state, where, true);
            }
            if (valid) state.mode = InputMode::Normal;
        }
        else if (overMinimap) state.minimapDrag = true;
        else if (overPanel) { }
        else if (state.mode == InputMode::Place) { if (onGround) PlaceBuilding(world, state, worldMouse); }
        else
        {
            state.selectionInput.dragging          = true;
            state.selectionInput.dragStartScreen   = mouse;
            state.selectionInput.dragCurrentScreen = mouse;
        }
    }

    if (state.minimapDrag)
    {
        // 미니맵은 위에서 내려다보는 2D 그대로: 지상 평면 좌표를 그대로 초점으로 옮긴다.
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) camera.focus = MinimapToWorld(world.map, mouse);
        else state.minimapDrag = false;
    }

    UpdateSelection(world, cam, state, alpha);

    // --- 오른쪽 버튼 ---
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && !CancelMode(state) && !state.spectator && !overPanel)
    {
        if (overMinimap)
        {
            ContextCommand(world, state, MinimapToWorld(world.map, mouse), nullptr, UnitHandle{});
        }
        else
        {
            UnitHandle  handle;
            const bool  hit    = PickAt(world, cam, mouse, alpha, ViewTeam(state), handle);
            const Unit* target = hit ? Resolve(world, handle) : nullptr;
            // 지형을 못 맞췄어도 개체를 가리켰으면 그 개체의 발밑을 목표로 삼는다.
            if (onGround || target != nullptr)
            {
                ContextCommand(world, state, onGround ? worldMouse : XY(target->position), target, handle);
            }
        }
    }
}

} // namespace rts
