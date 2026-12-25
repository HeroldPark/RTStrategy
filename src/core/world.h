// ============================================================================
//  world.h - 게임 상태 (맵 + 개체 슬롯 + 명령 큐)와 생성/제거/조회
// ============================================================================
#pragma once

#include "core/command.h"
#include "core/spatial_grid.h"
#include "core/tilemap.h"
#include "core/unit.h"

#include <cstdint>
#include <vector>

namespace rts
{

struct World
{
    TileMap                    map;       // 비어 있으면 장애물/경계 없음
    std::vector<Unit>          units;     // 슬롯 배열 (alive == false인 빈 슬롯 포함)
    std::vector<std::uint32_t> freeSlots; // 재사용할 빈 슬롯 (마지막에 빈 것부터)
    std::vector<Command>       pending;   // 아직 적용하지 않은 명령 (넣은 순서 유지)
    std::uint64_t              tick   = 0; // 지금까지 계산한 틱 수
    std::uint32_t              nextId = 1;
    int                        minerals[3] = { 0, 0, 0 }; // 팀 번호로 접근
    bool                       matchActive = false; // true면 본진을 모두 잃은 팀이 진다
    int                        winner      = 0;     // 0 진행 중, 1/2 승리 팀, 3 무승부
    std::uint32_t              pathCursor  = 0;     // 경로 계산을 이어서 할 슬롯
    std::vector<Command>       history;             // 적용한 명령 (리플레이용)
    bool                       fog = false;         // 전장의 안개
    std::vector<std::uint8_t>  visible[2];          // 팀별 지금 보이는 타일 (core/visibility.h)
    std::vector<std::uint8_t>  explored[2];         // 팀별 한 번이라도 본 타일

    SpatialGrid grid;       // separation 이웃 검색용 작업 공간
    SpatialGrid targetGrid; // 적 탐색용 작업 공간
};

// 움직이는 유닛 생성. 반환한 핸들로 조회한다.
UnitHandle SpawnUnit(World& world, Vector2 position, UnitKind kind = UnitKind::Soldier, int team = TEAM_PLAYER);
// 건물/광산 생성. (tileX, tileY)는 왼쪽 위 타일. complete = false면 공사 중.
UnitHandle SpawnStructure(World& world, UnitKind kind, int team, int tileX, int tileY, bool complete = true);

// 무효한 핸들이면 false
bool RemoveUnit(World& world, UnitHandle handle);

// 핸들이 가리키는 개체. 제거됐거나 범위 밖이면 nullptr.
// 반환한 포인터는 개체를 생성하면 무효가 될 수 있으므로 저장해 두지 않는다.
Unit*       Resolve(World& world, UnitHandle handle);
const Unit* Resolve(const World& world, UnitHandle handle);

// 살아 있는 슬롯 index의 핸들
UnitHandle HandleOf(const World& world, std::uint32_t index);

// 살아 있는 모든 움직이는 유닛의 핸들 (인덱스 순)
std::vector<UnitHandle> AliveUnits(const World& world);
int                     AliveCount(const World& world); // 건물 포함 전체

// --- 경제 조회 (입력과 AI가 명령을 내리기 전에 확인할 때도 쓴다) ---
int SupplyUsed(const World& world, int team); // 살아 있는 유닛 + 생산 대기열
int SupplyCap(const World& world, int team);  // 완성된 건물 합 (최대 maxSupply)
// 모함이 가진 드론 수 = 격납고에 든 것 + 지금 나가 있는 것. 모함이 아니면 0.
int DroneTotal(const World& world, UnitHandle carrier);
int DroneTotal(const World& world, const Unit& carrier);

// 가능하면 nullptr, 아니면 이유 (HUD에 그대로 표시)
const char* TrainError(const World& world, UnitHandle building, UnitKind kind);
const char* BuildError(const World& world, int team, UnitKind kind, Vector2 center);
// center에 지을 때의 왼쪽 위 타일
TileCoord FootprintTile(const TileMap& map, UnitKind kind, Vector2 center);

bool IsHostile(const Unit& a, const Unit& b);

// 명령을 큐에 넣는다. tick이 이미 지났으면 다음에 계산할 틱으로 맞춘다.
void EnqueueCommand(World& world, Command command);

} // namespace rts
