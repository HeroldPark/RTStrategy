// ============================================================================
//  audio.cpp - 효과음
// ============================================================================
#include "render/audio.h"

#include "core/visibility.h"

#include <algorithm>

namespace rts
{

namespace
{

constexpr int   kCount = 9;
constexpr const char* kFiles[kCount] = { "click", "command", "error", "attack", "ready",
                                         "built", "alarm",   "victory", "defeat" };
// 같은 소리를 다시 내기까지의 최소 간격 (초)
constexpr float kCooldown[kCount] = { 0.03f, 0.08f, 0.3f, 0.09f, 0.5f, 0.5f, 8.0f, 1.0f, 1.0f };

Sound  g_sounds[kCount]{};
double g_last[kCount]{};
bool   g_ready = false;

} // namespace

void LoadAudio(float volume)
{
    InitAudioDevice();
    g_ready = IsAudioDeviceReady();
    if (!g_ready) return;

    SetMasterVolume(volume);
    for (int i = 0; i < kCount; ++i)
    {
        g_sounds[i] = LoadSound(TextFormat("%sassets/sounds/%s.wav", GetApplicationDirectory(), kFiles[i]));
        g_last[i]   = -100.0;
    }
}

void UnloadAudio()
{
    if (!g_ready) return;
    for (Sound& s : g_sounds) UnloadSound(s);
    CloseAudioDevice();
    g_ready = false;
}

void PlaySfx(Sfx sound)
{
    const int i = static_cast<int>(sound);
    if (!g_ready || GetTime() - g_last[i] < kCooldown[i]) return;
    g_last[i] = GetTime();
    PlaySound(g_sounds[i]);
}

void ResetAudioWatch(const World& world, AudioWatch& watch)
{
    watch.tick   = world.tick;
    watch.nextId = world.nextId;
    watch.building.clear();
}

void ObserveAudio(const World& world, const RtsCamera& camera, int viewTeam, AudioWatch& watch)
{
    if (world.tick == watch.tick) return;

    // 3D 궤도 카메라라 정확한 화면 사각형이 사다리꼴이므로, 초점에서의 지상 거리로 어림잡는다.
    // 멀리서 일어난 피격은 경보로 알려 주기만 하면 되므로 이 정도로 충분하다.
    const float reach   = camera.distance * 0.8f;
    const float reachSq = reach * reach;

    for (const Unit& u : world.units)
    {
        if (!u.alive) continue;
        const bool onScreen = LengthSq(Vec2Sub(XY(u.position), camera.focus)) <= reachSq;

        if (onScreen && u.attackTick > watch.tick && CanSee(world, viewTeam, u)) PlaySfx(Sfx::Attack);
        if (viewTeam == TEAM_NEUTRAL || u.team != viewTeam) continue;

        if (!onScreen && u.hitTick > watch.tick) PlaySfx(Sfx::Alarm);
        if (u.id >= watch.nextId && !IsStructure(u.kind)) PlaySfx(Sfx::Ready);

        if (!IsStructure(u.kind)) continue;
        const auto found = std::find(watch.building.begin(), watch.building.end(), u.id);
        if (!u.complete && found == watch.building.end()) watch.building.push_back(u.id);
        else if (u.complete && found != watch.building.end())
        {
            watch.building.erase(found);
            PlaySfx(Sfx::Built);
        }
    }

    watch.tick   = world.tick;
    watch.nextId = world.nextId;
}

} // namespace rts
