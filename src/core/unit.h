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
    Soldier,
    Base,     // 본진: 일꾼 생산, 광물 반납
    Barracks, // 병영: 병사 생산
    Depot,    // 보급고: 인구 한도 증가
    Mine      // 광산 (중립)
};

constexpr int TEAM_NEUTRAL = 0;
constexpr int TEAM_PLAYER  = 1;
constexpr int TEAM_ENEMY   = 2;

inline const KindStats& StatsOf(UnitKind kind) { return GetRules().kinds[static_cast<int>(kind)]; }

inline bool IsStructure(UnitKind kind) { return StatsOf(kind).tiles > 0; }

// 개체가 따르고 있는 명령
enum class UnitOrder : std::uint8_t
{
    Idle,       // 명령 없음. 병사는 가까운 적을 자동 공격
    Move,       // target(그리고 waypoints)을 향해 이동. 도착 후에도 유지해 밀려나면 복귀
    Hold,       // 위치 고수: 밀려나지 않고, 사거리 안의 적만 공격
    Attack,     // targetUnit을 추격해 공격
    AttackMove, // target까지 가며 만나는 적을 공격
    Gather,     // targetUnit(광산)에서 캐서 본진에 반납
    Build       // targetUnit(공사 중인 건물)을 짓는다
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

    Vector2 position{ 0.0f, 0.0f };         // 현재(시뮬레이션) 위치. 건물은 중심
    Vector2 previousPosition{ 0.0f, 0.0f }; // 직전 틱 위치 (렌더 보간용)

    // --- 명령 ---
    UnitOrder            order = UnitOrder::Idle;
    Vector2              target{ 0.0f, 0.0f }; // Move/AttackMove의 목적지
    std::vector<Vector2> waypoints;            // target 다음에 차례로 갈 지점
    UnitHandle           targetUnit;           // Attack/Gather/Build 대상
    UnitHandle           engage;               // 자동으로 고른 교전 상대

    // --- 이동 ---
    Vector2              navGoal{ 0.0f, 0.0f }; // 지금 향하는 지점
    std::vector<Vector2> path;                  // navGoal까지의 중간 지점 (직선으로 갈 수 있으면 비움)
    bool                 needsPath = false;     // 경로 계산 대기
    int                  stuckTicks = 0;

    // --- 전투 / 경제 ---
    int           cooldown   = 0;
    std::uint64_t attackTick = 0; // 마지막으로 공격한 틱 + 1 (0 = 없음, 연출용)
    std::uint64_t hitTick    = 0; // 마지막으로 맞은 틱 + 1
    Vector2       attackPoint{ 0.0f, 0.0f };
    int           carrying   = 0; // 일꾼이 든 광물
    int           workTicks  = 0; // 채집 진행
    int           resources  = 0; // 광산 잔량

    // --- 건물 ---
    int                   tileX    = 0; // 왼쪽 위 타일
    int                   tileY    = 0;
    bool                  complete = true;
    int                   progress = 0; // 건설 또는 생산 진행 틱
    std::vector<UnitKind> queue;        // 생산 대기열
    Vector2               rally{ 0.0f, 0.0f };
    bool                  hasRally = false;
};

// 건물/광산이 차지하는 사각형
inline Rectangle FootprintOf(const Unit& u)
{
    const float size = StatsOf(u.kind).tiles * TILE_SIZE;
    return Rectangle{ u.position.x - size * 0.5f, u.position.y - size * 0.5f, size, size };
}

// 개체 몸체에서 point에 가장 가까운 점까지의 거리 (몸체 안이면 0)
inline float DistanceToBody(const Unit& u, Vector2 point)
{
    if (IsStructure(u.kind))
    {
        const Rectangle r = FootprintOf(u);
        const Vector2 nearest{ ClampF(point.x, r.x, r.x + r.width), ClampF(point.y, r.y, r.y + r.height) };
        return std::sqrt(LengthSq(Vec2Sub(point, nearest)));
    }
    return std::fmax(0.0f, std::sqrt(LengthSq(Vec2Sub(point, u.position))) - u.radius);
}

// 이전 틱 위치와 현재 틱 위치 사이를 alpha(0~1)로 보간한 "그리는 위치".
// 시뮬레이션은 20Hz로만 갱신되지만 렌더링은 60fps이므로, 이 보간 덕분에 부드럽게 움직인다.
inline Vector2 RenderPositionOf(const Unit& u, float alpha)
{
    return LerpVec2(u.previousPosition, u.position, alpha);
}

} // namespace rts
