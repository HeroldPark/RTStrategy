// ============================================================================
//  save.h - 저장/불러오기와 리플레이 (이진 형식)
//
//  저장: 게임 상태 전체 + AI 상태 + 시작 상태 + 지금까지의 명령.
//  리플레이: 시작 상태 + 명령 목록. 매 틱의 상태는 저장하지 않는다.
//  파일은 만든 실행 파일/밸런스(rules)와 같을 때만 읽는다. 손상된 파일은 오류를 돌려준다.
// ============================================================================
#pragma once

#include "core/ai.h"
#include "core/world.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace rts
{

std::string SerializeWorld(const World& world);
bool        DeserializeWorld(const std::string& data, World& world, std::string& error);

struct SavedGame
{
    World       world;
    AiState     ai[2];
    int         aiCount = 0;
    int         mode    = 0;  // 게임 종류 (main이 해석)
    std::string start;        // 시작 시점의 SerializeWorld() 결과
};

std::string SerializeGame(const SavedGame& game);
bool        DeserializeGame(const std::string& data, SavedGame& game, std::string& error);

struct Replay
{
    World                world;    // 시작 상태 (재생하면서 진행)
    std::vector<Command> commands; // 적용된 순서 = 틱 순서
    std::uint64_t        endTick = 0;
    std::size_t          cursor  = 0;
};

std::string SerializeReplay(const std::string& start, const World& finished);
bool        DeserializeReplay(const std::string& data, Replay& replay, std::string& error);

// SimulateTick 전에 호출: 이번 틱의 명령을 큐에 넣는다
void FeedReplay(Replay& replay, World& world);
inline bool ReplayFinished(const Replay& replay, const World& world) { return world.tick >= replay.endTick; }

} // namespace rts
