// ============================================================================
//  ai.h - 컴퓨터 플레이어
//
//  World를 읽기만 하고, 플레이어와 똑같이 명령 큐에 Command를 넣는다(치트 없음).
//  난수는 AiState의 시드 고정 생성기를 쓰므로 같은 시드면 같은 게임이 된다.
// ============================================================================
#pragma once

#include "core/world.h"

#include <cstdint>

namespace rts
{

struct AiState
{
    int           team     = TEAM_ENEMY;
    std::uint32_t rng      = 1;
    int           waveSize = GetRules().aiWaveSize; // 이만큼 병사가 모이면 공격

    AiState() = default;
    AiState(int side, std::uint32_t seed) : team(side), rng(seed == 0 ? 1 : seed) {}
};

// 매 틱 SimulateTick 전에 호출한다 (내부에서 AI_INTERVAL 틱마다만 판단).
void UpdateAi(World& world, AiState& ai);

} // namespace rts
