// ============================================================================
//  unit.h - 개체(유닛/건물/광산) 데이터
// ============================================================================
#pragma once

#include "core/config.h"
#include "core/math_util.h"
#include "core/rules.h"
#include "raylib.h"

#include <cstdint>
#include <vector>

namespace rts
{

enum class UnitKind : std::uint8_t
{
    Worker,
    Soldier,  // 병사: 지상만 친다 (공중은 해병·전투기·드론의 몫)
    Marine,   // 해병: 대공 사격이 되는 지상군. 사거리가 길고 비싸다
    Fighter,  // 전투기: 지형을 무시하고 나는 유닛
    Drone,    // 드론: 항공모함에서 출격하는 소형 요격기 (따로 명령할 수 없다)
    Carrier,  // 드론 항공모함: 드론을 싣고 다니며 교전할 때 내보낸다
    Base,     // 본진: 일꾼 생산, 광물 반납
    Barracks, // 병영: 병사 생산
    Airfield, // 공항: 전투기·드론 항공모함 생산
    Depot,    // 보급고: 인구 한도 증가
    Mine      // 광산 (중립)
};

constexpr int TEAM_NEUTRAL = 0;
constexpr int TEAM_PLAYER  = 1;
constexpr int TEAM_ENEMY   = 2;

inline const KindStats& StatsOf(UnitKind kind) { return GetRules().kinds[static_cast<int>(kind)]; }

inline bool IsStructure(UnitKind kind) { return StatsOf(kind).tiles > 0; }

// 나는 유닛인가. 능력치가 아니라 종류로 정해지는 성질이라 rules.json이 아니라 여기에 둔다.
//  - 지형을 무시한다: 경로탐색을 하지 않고 벽·절벽·건물을 그대로 지나간다
//  - 지면이 아니라 지형 위 FLIGHT_HEIGHT 높이를 난다
//  - 밀어내기(separation)는 같은 층끼리만 (지상 유닛과 겹쳐도 서로 밀지 않는다)
inline bool IsFlying(UnitKind kind)
{
    return kind == UnitKind::Fighter || kind == UnitKind::Drone || kind == UnitKind::Carrier;
}

// 스스로 적을 찾아 싸우는 종류. 일꾼은 여기 없지만 공격 명령을 받으면 때린다.
inline bool IsArmed(UnitKind kind)
{
    return kind == UnitKind::Soldier || kind == UnitKind::Marine || kind == UnitKind::Fighter ||
           kind == UnitKind::Drone;
}

// 공중을 칠 수 있는 종류. 지상 보병 중에는 해병만 된다 — 병사로는 전투기를 떨어뜨릴 수 없다.
inline bool CanHitAir(UnitKind kind)
{
    return kind == UnitKind::Marine || kind == UnitKind::Fighter || kind == UnitKind::Drone;
}

// 개체가 따르고 있는 명령
enum class UnitOrder : std::uint8_t
{
    Idle,       // 명령 없음. 병사는 가까운 적을 자동 공격
    Move,       // target(그리고 waypoints)을 향해 이동. 도착 후에도 유지해 밀려나면 복귀
    Hold,       // 위치 고수: 밀려나지 않고, 사거리 안의 적만 공격
    Attack,     // targetUnit을 추격해 공격
    AttackMove, // target까지 가며 만나는 적을 공격
    Gather,     // targetUnit(광산)에서 캐서 본진에 반납
    Build,      // targetUnit(공사 중인 건물)을 짓는다
    Patrol      // patrolA <-> patrolB를 왕복. 가는 길의 적은 AttackMove처럼 자동 교전한다
};

// 개체를 가리키는 핸들 = 슬롯 인덱스 + 세대(generation).
// 개체가 제거되면 슬롯의 generation이 올라가므로, 그 슬롯이 재사용돼도 옛 핸들은 무효가 된다.
// 오래 들고 있어야 하는 곳(선택, 컨트롤 그룹, 명령, 공격 대상)은 이것을 저장하고 Resolve()로 조회한다.
struct UnitHandle
{
    std::uint32_t index      = 0;
    std::uint32_t generation = 0; // 0은 어떤 개체도 가리키지 않는다
};

inline bool operator==(UnitHandle a, UnitHandle b)
{
    return a.index == b.index && a.generation == b.generation;
}

struct Unit
{
    std::uint32_t id         = 0;    // 고유 ID (로그/디버깅용, 재사용하지 않음)
    std::uint32_t generation = 1;    // 슬롯 세대 번호 (제거할 때마다 +1)
    bool          alive      = true; // false면 빈 슬롯: 모든 순회에서 건너뛴다
    UnitKind      kind       = UnitKind::Soldier;
    std::uint8_t  team       = TEAM_PLAYER;
    int           hp         = 1;
    float         radius     = UNIT_RADIUS;

    // x, y = 지상 평면 / z = 지면 높이 (math_util.h의 좌표 규약)
    Vector3 position{ 0.0f, 0.0f, 0.0f };         // 현재(시뮬레이션) 위치. 건물은 중심
    Vector3 previousPosition{ 0.0f, 0.0f, 0.0f }; // 직전 틱 위치 (렌더 보간용)

    // --- 명령 ---
    UnitOrder            order = UnitOrder::Idle;
    Vector3              target{ 0.0f, 0.0f, 0.0f }; // Move/AttackMove의 목적지
    std::vector<Vector3> waypoints;                  // target 다음에 차례로 갈 지점
    UnitHandle           targetUnit;                 // Attack/Gather/Build 대상
    UnitHandle           engage;                     // 자동으로 고른 교전 상대
    Vector3              patrolA{ 0.0f, 0.0f, 0.0f }; // Patrol의 양 끝점 (target이 지금 향하는 쪽)
    Vector3              patrolB{ 0.0f, 0.0f, 0.0f };
    bool                 patrolForward = true;        // true면 target == patrolB 방향으로 가는 중

    // --- 이동 ---
    Vector3              navGoal{ 0.0f, 0.0f, 0.0f }; // 지금 향하는 지점
    std::vector<Vector3> path;                        // navGoal까지의 중간 지점 (직선이면 비움)
    bool                 needsPath = false;           // 경로 계산 대기
    int                  stuckTicks = 0;

    // --- 전투 / 경제 ---
    int           cooldown   = 0;
    std::uint64_t attackTick = 0; // 마지막으로 공격한 틱 + 1 (0 = 없음, 연출용)
    std::uint64_t hitTick    = 0; // 마지막으로 맞은 틱 + 1
    Vector3       attackPoint{ 0.0f, 0.0f, 0.0f };
    int           carrying   = 0; // 일꾼이 든 광물
    int           workTicks  = 0; // 채집 진행
    int           resources  = 0; // 광산 잔량

    // --- 드론 항공모함 ---
    UnitHandle    carrier;      // 드론: 소속 모함 (모함이 사라지면 드론도 사라진다)
    int           drones   = 0; // 모함: 격납고에 들어 있는(아직 내보내지 않은) 드론 수

    // --- 건물 ---
    int                   tileX    = 0; // 왼쪽 위 타일
    int                   tileY    = 0;
    bool                  complete = true;
    int                   progress = 0; // 건설 또는 생산 진행 틱
    std::vector<UnitKind> queue;        // 생산 대기열
    Vector3               rally{ 0.0f, 0.0f, 0.0f };
    bool                  hasRally = false;
};

// 건물/광산이 지상 평면에서 차지하는 사각형 (높이는 position.z)
inline Rectangle FootprintOf(const Unit& u)
{
    const float size = StatsOf(u.kind).tiles * TILE_SIZE;
    return Rectangle{ u.position.x - size * 0.5f, u.position.y - size * 0.5f, size, size };
}

// attacker가 victim을 때릴 수 있는가. 공중에 뜬 상대는 대공 사격이 되는 쪽만 칠 수 있다.
// 탐색(FindEnemy) · 교전 유지(Engage) · 공격 명령(Decide) · 실제 피해(ResolveAttacks) 네 곳에서 모두 본다.
inline bool CanAttack(const Unit& attacker, const Unit& victim)
{
    return !IsFlying(victim.kind) || CanHitAir(attacker.kind);
}

// 개체 몸체에서 point에 가장 가까운 점까지의 거리 (몸체 안이면 0). 높이차를 포함한다.
// 실제로 "닿아야" 하는 판정(채집·건설처럼 건물에 붙기)에 쓴다. 사거리는 아래 GroundDistanceToBody.
inline float DistanceToBody(const Unit& u, Vector3 point)
{
    if (IsStructure(u.kind))
    {
        const Rectangle r = FootprintOf(u);
        const Vector2 nearest{ ClampF(point.x, r.x, r.x + r.width), ClampF(point.y, r.y, r.y + r.height) };
        const float   flat = LengthSq(Vec2Sub(XY(point), nearest));
        const float   dz   = point.z - u.position.z;
        return std::sqrt(flat + dz * dz);
    }
    return std::fmax(0.0f, std::sqrt(LengthSq(Vec3Sub(point, u.position))) - u.radius);
}

// 높이를 무시하고 지상 평면에서만 잰 거리. 사거리 판정은 이것을 쓴다 —
// 높이까지 넣으면 지상 유닛이 머리 위 전투기를 영영 맞힐 수 없다(사거리 < 비행 고도).
// 2D 시절과 같은 규칙이라 지상전의 감각도 그대로 유지된다.
inline float GroundDistanceToBody(const Unit& u, Vector3 point)
{
    if (IsStructure(u.kind))
    {
        const Rectangle r = FootprintOf(u);
        const Vector2 nearest{ ClampF(point.x, r.x, r.x + r.width), ClampF(point.y, r.y, r.y + r.height) };
        return std::sqrt(LengthSq(Vec2Sub(XY(point), nearest)));
    }
    return std::fmax(0.0f, std::sqrt(GroundDistSq(point, u.position)) - u.radius);
}

// 이전 틱 위치와 현재 틱 위치 사이를 alpha(0~1)로 보간한 "그리는 위치".
// 시뮬레이션은 20Hz로만 갱신되지만 렌더링은 60fps이므로, 이 보간 덕분에 부드럽게 움직인다.
inline Vector3 RenderPositionOf(const Unit& u, float alpha)
{
    return LerpVec3(u.previousPosition, u.position, alpha);
}

} // namespace rts
