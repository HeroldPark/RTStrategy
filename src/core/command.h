// ============================================================================
//  command.h - 명령 (입력/AI -> 시뮬레이션)
//
//  게임 상태를 바꾸는 외부 요청은 모두 Command로 만들어 큐에 넣는다.
//  시뮬레이션이 정해진 틱에 적용하므로, "초기 상태 + 명령 목록"만 있으면 같은 게임이
//  그대로 재현된다 (리플레이/멀티플레이의 기초).
// ============================================================================
#pragma once

#include "core/unit.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace rts
{

enum class CommandType : std::uint8_t
{
    Move,       // units를 position 중심의 격자 대형으로 이동 (queued면 경유지로 추가)
    AttackMove, // Move와 같지만 가는 길의 적을 공격
    Attack,     // units가 target을 공격
    Stop,       // 명령 취소
    Hold,       // 위치 고수
    Gather,     // 일꾼 units가 광산 target에서 채집
    Build,      // 일꾼 units가 position에 kind 건물을 짓는다 (target이 유효하면 그 공사를 이어서)
    Train,      // 건물 units[0]에서 kind 생산을 대기열에 추가
    Rally,      // 건물 units의 집결 지점
    Spawn,      // position 주변에 count기 생성 (디버그/테스트)
    Remove,     // units 제거 (디버그/테스트)
    Patrol      // units가 지금 위치와 position 사이를 왕복 (가는 길의 적은 자동 교전)
};

struct Command
{
    CommandType             type = CommandType::Stop;
    std::uint8_t            team = TEAM_NEUTRAL; // 0이 아니면 이 팀의 개체에만 적용
    std::vector<UnitHandle> units;               // 대상 (적용 시점에 무효인 핸들은 무시)
    UnitHandle              target;
    Vector3                 position{ 0.0f, 0.0f, 0.0f };
    UnitKind                kind   = UnitKind::Soldier;
    bool                    queued = false;
    int                     count  = 0;
    std::uint64_t           tick   = 0;          // 발행 틱: 이 틱을 계산할 때 적용

    static Command Move(std::vector<UnitHandle> who, Vector3 where, bool append = false)
    {
        Command c = Make(CommandType::Move, std::move(who));
        c.position = where;
        c.queued   = append;
        return c;
    }
    static Command AttackMove(std::vector<UnitHandle> who, Vector3 where, bool append = false)
    {
        Command c = Move(std::move(who), where, append);
        c.type = CommandType::AttackMove;
        return c;
    }
    static Command Attack(std::vector<UnitHandle> who, UnitHandle enemy)
    {
        Command c = Make(CommandType::Attack, std::move(who));
        c.target = enemy;
        return c;
    }
    static Command Gather(std::vector<UnitHandle> who, UnitHandle mine)
    {
        Command c = Make(CommandType::Gather, std::move(who));
        c.target = mine;
        return c;
    }
    // where: 지금 위치의 반대쪽 끝점. SetOrder 시점의 현재 위치가 다른 쪽 끝점이 된다.
    static Command Patrol(std::vector<UnitHandle> who, Vector3 where)
    {
        Command c = Make(CommandType::Patrol, std::move(who));
        c.position = where;
        return c;
    }
    static Command Stop(std::vector<UnitHandle> who)   { return Make(CommandType::Stop, std::move(who)); }
    static Command Hold(std::vector<UnitHandle> who)   { return Make(CommandType::Hold, std::move(who)); }
    static Command Remove(std::vector<UnitHandle> who) { return Make(CommandType::Remove, std::move(who)); }
    // position은 짓고 싶은 자리의 중심
    static Command Build(std::vector<UnitHandle> who, UnitKind what, Vector3 where)
    {
        Command c = Make(CommandType::Build, std::move(who));
        c.kind     = what;
        c.position = where;
        return c;
    }
    static Command Resume(std::vector<UnitHandle> who, UnitHandle site)
    {
        Command c = Make(CommandType::Build, std::move(who));
        c.target = site;
        return c;
    }
    static Command Train(UnitHandle building, UnitKind what)
    {
        Command c = Make(CommandType::Train, { building });
        c.kind = what;
        return c;
    }
    static Command Rally(std::vector<UnitHandle> buildings, Vector3 where)
    {
        Command c = Make(CommandType::Rally, std::move(buildings));
        c.position = where;
        return c;
    }
    static Command Spawn(Vector3 where, int howMany, UnitKind what = UnitKind::Soldier, int side = TEAM_PLAYER)
    {
        Command c = Make(CommandType::Spawn, {});
        c.position = where;
        c.count    = howMany;
        c.kind     = what;
        c.team     = static_cast<std::uint8_t>(side);
        return c;
    }

    // --- 지상 평면(Vector2) 편의 오버로드 ---
    // 명령의 목표는 본질적으로 "지면 위의 한 지점"이고, 높이는 적용 시점에 지형에서 정해진다
    // (simulation.cpp의 Grounded). 마우스 picking과 테스트는 평면 좌표를 그대로 넘기면 된다.
    static Command Move(std::vector<UnitHandle> who, Vector2 where, bool append = false)
    {
        return Move(std::move(who), XYZ(where, 0.0f), append);
    }
    static Command AttackMove(std::vector<UnitHandle> who, Vector2 where, bool append = false)
    {
        return AttackMove(std::move(who), XYZ(where, 0.0f), append);
    }
    static Command Patrol(std::vector<UnitHandle> who, Vector2 where)
    {
        return Patrol(std::move(who), XYZ(where, 0.0f));
    }
    static Command Build(std::vector<UnitHandle> who, UnitKind what, Vector2 where)
    {
        return Build(std::move(who), what, XYZ(where, 0.0f));
    }
    static Command Rally(std::vector<UnitHandle> buildings, Vector2 where)
    {
        return Rally(std::move(buildings), XYZ(where, 0.0f));
    }
    static Command Spawn(Vector2 where, int howMany, UnitKind what = UnitKind::Soldier, int side = TEAM_PLAYER)
    {
        return Spawn(XYZ(where, 0.0f), howMany, what, side);
    }

private:
    static Command Make(CommandType what, std::vector<UnitHandle> who)
    {
        Command c;
        c.type  = what;
        c.units = std::move(who);
        return c;
    }
};

} // namespace rts
