// ============================================================================
//  audio.h - 효과음 (프레젠테이션 계층: World를 읽기만 한다)
// ============================================================================
#pragma once

#include "input/input.h"

#include <cstdint>
#include <vector>

namespace rts
{

enum class Sfx { Click, Command, Error, Attack, Ready, Built, Alarm, Victory, Defeat };

// 장치가 없으면 조용히 넘어간다
void LoadAudio(float volume);
void UnloadAudio();
void PlaySfx(Sfx sound);

// 지난 프레임 이후의 변화를 소리로 알린다
struct AudioWatch
{
    std::uint64_t              tick   = 0;
    std::uint32_t              nextId = 1;
    std::vector<std::uint32_t> building; // 공사 중인 내 건물의 id
};

void ResetAudioWatch(const World& world, AudioWatch& watch);
// camera: "화면 안인지"를 판단하는 데만 쓴다 (초점에서 얼마나 떨어졌는지)
void ObserveAudio(const World& world, const RtsCamera& camera, int viewTeam, AudioWatch& watch);

} // namespace rts
