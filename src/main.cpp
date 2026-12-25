// ============================================================================
//  Raylib RTS Starter  (C++17 + raylib 5.5)
//  WSL2 Ubuntu + CMake에서 바로 빌드·실행할 수 있는 최소 RTS 엔진 골격
// ----------------------------------------------------------------------------
//  [구조 한눈에 보기]
//   core/      -> rts_core 라이브러리 (창/입력/시간 API 금지, tests/에서 창 없이 단위 테스트)
//     unit.h, command.h, world.*       : 개체/명령/게임 상태
//     tilemap.*, pathfinding.*         : 타일 맵, A*
//     visibility.*, save.*, rules.*    : 전장의 안개, 저장/리플레이, 밸런스 데이터
//     simulation.*, ai.*, match.*      : 20Hz 게임 규칙, 컴퓨터 플레이어, 시작 상태
//   input/     : (프레임 단위) 카메라, 선택, 명령 발행, UI 배치
//   render/    : (최대 60fps) 월드 + HUD + 메뉴, 효과음
//   platform/  : 창 생성 (MSAA 미지원 드라이버 재시도, 실패 안내), 설정/저장 파일
//   main.cpp   : 게임 상태 전환(메뉴/진행/일시정지/결과)과 accumulator 루프
// ============================================================================

#include "core/ai.h"
#include "core/match.h"
#include "core/save.h"
#include "core/simulation.h"
#include "input/input.h"
#include "platform/platform.h"
#include "platform/settings.h"
#include "render/audio.h"
#include "render/render.h"

#include "raylib.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <numeric>
#include <string>

namespace
{

using namespace rts;

enum class Screen { Menu, Playing, Paused, Result };
enum class GameMode { VsAi, Sandbox, WatchAi };

constexpr std::array<float, 5> kSpeeds{ 0.5f, 1.0f, 2.0f, 4.0f, 8.0f };
constexpr int                  kMaxTicksPerFrame = 16; // 느린 PC에서 틱이 끝없이 밀리지 않게

// 한 판의 상태
struct Session
{
    World                  world;
    InputState             input;
    GameMode               mode = GameMode::VsAi;
    std::array<AiState, 2> ai{};
    int                    aiCount     = 0;
    std::string            start;              // 시작 시점 상태 (저장/리플레이용)
    Replay                 replay;             // 재생 중일 때의 명령 목록
    bool                   replaying   = false;
    float                  accumulator = 0.0f;
    int                    speed       = 1;    // kSpeeds 인덱스
    std::array<float, 20>  tickMs{};           // 최근 1초의 틱당 시뮬레이션 시간
    SimStats               stats;
    RenderCache            renderCache;
    AudioWatch             audio;
};

struct App
{
    MapData     map;
    bool        hasMap = false;
    Settings    settings;
    std::string savePath, replayPath;
    Session     session;
    RtsCamera   camera{};
    Screen      screen = Screen::Menu;
};

void Say(Session& s, const char* text)
{
    s.input.message     = text;
    s.input.messageTime = 2.5f;
}

// 화면 전역 한글/영어 전환: 설정에 바로 저장해 다음 실행에도 남긴다
void ToggleLanguage(App& app)
{
    app.settings.language = app.settings.language == Language::Korean ? Language::English : Language::Korean;
    app.session.input.language = app.settings.language;
    SaveSettings(app.settings);
}

void FocusOwnBase(App& app)
{
    for (const Unit& u : app.session.world.units)
    {
        if (u.alive && u.kind == UnitKind::Base && u.team == TEAM_PLAYER) app.camera.focus = XY(u.position);
    }
}

// world, mode, replaying이 정해진 뒤 화면 상태를 맞춘다
void EnterSession(App& app)
{
    Session& s = app.session;
    s.input.keys      = app.settings.keys;
    s.input.language  = app.settings.language;
    s.input.sandbox   = s.mode == GameMode::Sandbox && !s.replaying;
    s.input.spectator = s.mode == GameMode::WatchAi || s.replaying;

    app.camera = CreateCamera();
    if (s.mode == GameMode::VsAi) FocusOwnBase(app);
    if (s.mode == GameMode::WatchAi) app.camera.distance = CAMERA_MAX_DIST;
    ResetAudioWatch(s.world, s.audio);
    app.screen = Screen::Playing;
}

void StartGame(App& app, GameMode mode)
{
    if (mode != GameMode::Sandbox && !app.hasMap) return;

    Session& s = app.session;
    s      = Session{};
    s.mode = mode;

    // 게임마다 다른 AI 시드 (시드는 창 계층에서 정하고, core는 받은 값만 쓴다)
    const auto seed = static_cast<std::uint32_t>(std::time(nullptr));
    s.world = mode == GameMode::Sandbox ? CreateSandbox() : CreateMatch(app.map);
    if (mode == GameMode::VsAi)
    {
        s.ai[0]   = AiState(TEAM_ENEMY, seed);
        s.aiCount = 1;
    }
    else if (mode == GameMode::WatchAi)
    {
        s.ai      = { AiState(TEAM_PLAYER, seed), AiState(TEAM_ENEMY, seed * 7919u + 1u) };
        s.aiCount = 2;
    }
    s.start = SerializeWorld(s.world);
    EnterSession(app);
}

bool SaveGame(App& app)
{
    const Session& s = app.session;
    if (s.replaying) return false;
    SavedGame game;
    game.world   = s.world;
    game.ai[0]   = s.ai[0];
    game.ai[1]   = s.ai[1];
    game.aiCount = s.aiCount;
    game.mode    = static_cast<int>(s.mode);
    game.start   = s.start;
    return WriteFile(app.savePath, SerializeGame(game));
}

// 실패하면 현재 게임을 그대로 두고 이유를 돌려준다
bool LoadGame(App& app, std::string& error)
{
    std::string data;
    SavedGame   game;
    if (!ReadFile(app.savePath, data)) { error = "no saved game"; return false; }
    if (!DeserializeGame(data, game, error)) return false;

    Session& s = app.session;
    s         = Session{};
    s.mode    = static_cast<GameMode>(std::clamp(game.mode, 0, 2));
    s.world   = std::move(game.world);
    s.ai      = { game.ai[0], game.ai[1] };
    s.aiCount = game.aiCount;
    s.start   = std::move(game.start);
    EnterSession(app);
    Say(s, Tr(s.input.language, "저장한 게임을 불러왔습니다"));
    return true;
}

void SaveReplay(App& app)
{
    const Session& s = app.session;
    if (s.replaying || s.world.tick == 0) return;
    if (!WriteFile(app.replayPath, SerializeReplay(s.start, s.world)))
        std::fprintf(stderr, "[rts_starter] cannot write %s\n", app.replayPath.c_str());
}

bool WatchReplay(App& app, std::string& error)
{
    std::string data;
    Replay      replay;
    if (!ReadFile(app.replayPath, data)) { error = "no replay"; return false; }
    if (!DeserializeReplay(data, replay, error)) return false;

    Session& s  = app.session;
    s           = Session{};
    s.mode      = GameMode::WatchAi;
    s.replaying = true;
    s.world     = std::move(replay.world);
    s.replay    = std::move(replay);
    EnterSession(app);
    return true;
}

bool Finished(const Session& s)
{
    return s.world.winner != 0 || (s.replaying && ReplayFinished(s.replay, s.world));
}

// 고정 틱 시뮬레이션: accumulator에 (프레임 시간 x 게임 속도)를 쌓고, FIXED_DT마다 한 틱 실행
void Advance(Session& s, float frameTime)
{
    s.accumulator += frameTime * kSpeeds[s.speed];
    for (int n = 0; n < kMaxTicksPerFrame && s.accumulator >= FIXED_DT && !Finished(s); ++n)
    {
        const double start = GetTime();
        if (s.replaying) FeedReplay(s.replay, s.world);
        else
        {
            for (int a = 0; a < s.aiCount; ++a) UpdateAi(s.world, s.ai[a]);
        }
        SimulateTick(s.world, FIXED_DT); // 큐에 쌓인 명령도 여기서 적용된다
        s.tickMs[s.world.tick % s.tickMs.size()] = static_cast<float>((GetTime() - start) * 1000.0);
        s.accumulator -= FIXED_DT;

        const std::size_t samples = std::min<std::size_t>(s.world.tick, s.tickMs.size());
        s.stats.averageMs = std::accumulate(s.tickMs.begin(), s.tickMs.end(), 0.0f) / static_cast<float>(samples);
        s.stats.peakMs    = *std::max_element(s.tickMs.begin(), s.tickMs.end());
    }
    s.accumulator = std::fmin(s.accumulator, FIXED_DT);
}

bool LoadMap(MapData& out, std::string& error)
{
    std::string text;
    if (!ReadFile(std::string(GetApplicationDirectory()) + "assets/maps/default.txt", text))
    {
        error = "map file not found";
        return false;
    }
    return ParseMap(text, out, error);
}

// assets/data/rules.json. 잘못되면 기본값으로 진행하고 이유를 알린다.
std::string LoadRules()
{
    std::string text, error;
    Rules       rules;
    if (!ReadFile(std::string(GetApplicationDirectory()) + "assets/data/rules.json", text))
        error = "file not found";
    else if (LoadRulesJson(text, rules, error))
        SetRules(rules);
    if (!error.empty()) std::fprintf(stderr, "[rts_starter] rules.json: %s - using defaults\n", error.c_str());
    return error;
}

bool Exists(const std::string& path) { return FileExists(path.c_str()); }

void OnButton(App& app, UiAction action, bool& quit)
{
    Session&    s = app.session;
    std::string error;
    switch (action)
    {
    case UiAction::PlayVsAi: StartGame(app, GameMode::VsAi); break;
    case UiAction::Sandbox:  StartGame(app, GameMode::Sandbox); break;
    case UiAction::WatchAi:  StartGame(app, GameMode::WatchAi); break;
    case UiAction::Restart:
        if (s.replaying) WatchReplay(app, error);
        else StartGame(app, s.mode);
        break;
    case UiAction::Resume: app.screen = Screen::Playing; break;
    case UiAction::SaveGame:
        Say(s, SaveGame(app) ? Tr(s.input.language, "저장했습니다") : Tr(s.input.language, "저장할 수 없습니다"));
        app.screen = Screen::Playing;
        break;
    case UiAction::LoadGame:
        if (!LoadGame(app, error)) std::fprintf(stderr, "[rts_starter] load: %s\n", error.c_str());
        break;
    case UiAction::WatchReplay:
        if (!WatchReplay(app, error)) std::fprintf(stderr, "[rts_starter] replay: %s\n", error.c_str());
        break;
    case UiAction::MainMenu:
        if (app.screen == Screen::Paused) SaveReplay(app);
        app.screen = Screen::Menu;
        break;
    case UiAction::Quit: quit = true; break;
    case UiAction::ToggleLanguage: ToggleLanguage(app); break;
    default: break;
    }
}

void UpdatePlaying(App& app, float frameTime, float& alpha)
{
    Session&           s    = app.session;
    const KeyBindings& keys = app.settings.keys;

    if (IsKeyPressed(KEY_ESCAPE) && !CancelMode(s.input)) app.screen = Screen::Paused;
    if (IsKeyPressed(keys.speedUp)) s.speed = std::min<int>(s.speed + 1, kSpeeds.size() - 1);
    if (IsKeyPressed(keys.speedDown)) s.speed = std::max(s.speed - 1, 0);
    if (IsKeyPressed(keys.quickSave))
        Say(s, SaveGame(app) ? Tr(s.input.language, "저장했습니다") : Tr(s.input.language, "저장할 수 없습니다"));
    if (IsKeyPressed(keys.quickLoad) && !s.replaying)
    {
        std::string error;
        if (!LoadGame(app, error))
        {
            std::fprintf(stderr, "[rts_starter] load: %s\n", error.c_str());
            Say(s, Tr(s.input.language, "불러올 수 없습니다"));
        }
    }

    UpdateCameraInput(app.camera, s.world.map, keys, frameTime);
    Advance(s, frameTime);
    // 다음 렌더 프레임에서 "직전 틱 <-> 현재 틱" 사이를 얼마나 보간할지 (0.0 ~ 1.0)
    alpha = s.accumulator / FIXED_DT;
    // 여기서 넣은 명령은 다음 시뮬레이션 틱부터 반영된다
    UpdateGameInput(s.world, app.camera, s.input, alpha, frameTime);

    if (s.input.cue == Cue::Click) PlaySfx(Sfx::Click);
    if (s.input.cue == Cue::Command) PlaySfx(Sfx::Command);
    if (s.input.cue == Cue::Error) PlaySfx(Sfx::Error);
    s.input.cue = Cue::None;
    ObserveAudio(s.world, app.camera, ViewTeam(s.input), s.audio);

    if (Finished(s))
    {
        SaveReplay(app);
        const bool lost = s.mode == GameMode::VsAi && !s.replaying && s.world.winner != TEAM_PLAYER;
        PlaySfx(lost ? Sfx::Defeat : Sfx::Victory);
        app.screen = Screen::Result;
    }
}

void DrawFrame(App& app, float alpha)
{
    Session&   s         = app.session;
    const bool hasSave   = Exists(app.savePath);
    const bool hasReplay = Exists(app.replayPath);

    const Language lang = app.settings.language;
    const int      languageKey = app.settings.keys.language;

    ClearBackground(Color{ 20, 23, 32, 255 });
    if (app.screen != Screen::Menu)
    {
        const char* mode = Tr(lang, s.replaying ? "리플레이" : s.mode == GameMode::Sandbox ? "샌드박스" : "관전");
        DrawWorld(s.world, app.camera, s.input, s.renderCache, alpha); // 안에서 BeginMode3D까지 한다
        DrawHud(s.world, s.input, app.camera, s.stats, kSpeeds[s.speed], mode);
    }

    if (app.screen == Screen::Menu)
    {
        DrawMenu(MenuKind::Main, "RAYLIB RTS",
                 Tr(lang, app.hasMap ? "적의 본진을 파괴하세요" : "맵 파일이 없습니다"), hasSave, hasReplay, lang,
                 languageKey);
    }
    else if (app.screen == Screen::Paused)
    {
        DrawMenu(MenuKind::Paused, Tr(lang, "일시정지"), Tr(lang, "Esc: 계속하기"), hasSave && !s.replaying,
                 hasReplay, lang, languageKey);
    }
    else if (app.screen == Screen::Result)
    {
        const int   winner = s.world.winner;
        const char* title  = winner == 0 ? Tr(lang, "리플레이 끝")
                           : winner == 3 ? Tr(lang, "무승부")
                           : (s.mode == GameMode::WatchAi || s.replaying)
                                 ? Tr(lang, winner == TEAM_PLAYER ? "파랑 승리" : "빨강 승리")
                                 : Tr(lang, winner == TEAM_PLAYER ? "승리" : "패배");
        const int seconds = static_cast<int>(s.world.tick * FIXED_DT);
        DrawMenu(MenuKind::Result, title, TextFormat(Tr(lang, "게임 시간 %02d:%02d"), seconds / 60, seconds % 60),
                 hasSave, hasReplay, lang, languageKey);
    }
}

// 성능 측정 (--bench N): 유닛 N기를 계속 이동시키며 FPS와 틱 시간을 재고 종료한다
void RunBench(App& app, int count)
{
    constexpr double kSeconds = 20.0, kWarmup = 2.0;

    StartGame(app, GameMode::Sandbox);
    Session& s = app.session;
    s.world    = app.hasMap ? CreateMatch(app.map) : CreateSandbox();
    s.world.matchActive = false; // 승패 판정 없이
    std::vector<UnitHandle> units;
    const int side = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count))));
    for (int i = 0; i < count; ++i)
    {
        const Vector2 p{ (i % side - side / 2) * 26.0f, (i / side - side / 2) * 26.0f };
        units.push_back(SpawnUnit(s.world, PushOutOfWalls(s.world.map, p, p, 14.0f)));
    }
    app.camera      = CreateCamera();
    app.camera.distance = CAMERA_MAX_DIST;

    double sumMs = 0.0, peakMs = 0.0, begin = GetTime(), nextOrder = 0.0, measureStart = 0.0;
    long   ticks = 0, frames = 0;
    int    leg = 0;
    while (!WindowShouldClose() && GetTime() - begin < kSeconds)
    {
        const double elapsed = GetTime() - begin;
        if (elapsed >= nextOrder)
        {
            const float x = (leg++ % 2 == 0) ? 900.0f : -900.0f;
            EnqueueCommand(s.world, Command::Move(units, Vector2{ x, 0.0f }));
            nextOrder += 6.0;
        }
        const std::uint64_t before = s.world.tick;
        Advance(s, std::fmin(GetFrameTime(), MAX_FRAME_TIME));
        if (elapsed >= kWarmup)
        {
            if (frames == 0) measureStart = GetTime();
            ++frames;
            if (s.world.tick != before)
            {
                const double ms = s.tickMs[s.world.tick % s.tickMs.size()];
                sumMs += ms;
                peakMs = std::max(peakMs, ms);
                ++ticks;
            }
        }
        BeginDrawing();
        DrawFrame(app, s.accumulator / FIXED_DT);
        EndDrawing();
    }
    std::printf("bench: units=%zu fps=%.1f tick_avg=%.2fms tick_peak=%.2fms\n", AliveUnits(s.world).size(),
                (frames - 1) / std::max(GetTime() - measureStart, 0.001), sumMs / std::max(ticks, 1L), peakMs);
}

} // namespace

int main(int argc, char* argv[])
{
    App app;
    app.settings = LoadSettings();
    InitGameWindow(argv, app.settings.width, app.settings.height); // 실패 시 반환하지 않음
    SetExitKey(KEY_NULL); // Esc는 취소/일시정지에 쓴다
    LoadRenderAssets();   // GPU 텍스처를 만들므로 창 생성 뒤에 호출
    LoadAudio(app.settings.volume);

    LoadRules();
    std::string mapError;
    app.hasMap = LoadMap(app.map, mapError);
    if (!app.hasMap) std::fprintf(stderr, "[rts_starter] %s\n", mapError.c_str());

    app.savePath   = DataDir() + "quicksave.bin";
    app.replayPath = DataDir() + "last.replay";
    app.camera     = CreateCamera();

    int bench = 0;
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (std::strcmp(argv[i], "--bench") == 0) bench = std::clamp(std::atoi(argv[i + 1]), 1, 5000);
    }
    if (bench > 0) RunBench(app, bench);

    bool quit = bench > 0;
    while (!quit && !WindowShouldClose())
    {
        // 프레임이 크게 튀어도(창 드래그, 일시 정지 등) 한 번에 너무 많은 틱이 몰리지 않게 제한
        const float frameTime = std::fmin(GetFrameTime(), MAX_FRAME_TIME);
        float       alpha     = app.session.accumulator / FIXED_DT;

        // --- 언어 전환: 화면/단축키 어디서나 동작, 다른 클릭 처리보다 먼저 가로챈다 ---
        if (IsKeyPressed(app.settings.keys.language)) ToggleLanguage(app);

        // --- 메뉴 클릭 ---
        const MenuKind menu = app.screen == Screen::Menu ? MenuKind::Main
                            : app.screen == Screen::Paused ? MenuKind::Paused : MenuKind::Result;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), LanguageButtonRect()))
        {
            PlaySfx(Sfx::Click);
            OnButton(app, UiAction::ToggleLanguage, quit);
        }
        else if (app.screen != Screen::Playing && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            const bool hasSave = Exists(app.savePath) && !(menu == MenuKind::Paused && app.session.replaying);
            for (const UiButton& button : MenuButtons(menu, hasSave, Exists(app.replayPath), app.settings.language))
            {
                if (!CheckCollisionPointRec(GetMousePosition(), button.rect)) continue;
                PlaySfx(Sfx::Click);
                OnButton(app, button.action, quit);
                break;
            }
        }
        else if (app.screen == Screen::Playing)
        {
            UpdatePlaying(app, frameTime, alpha);
        }
        else if (app.screen == Screen::Paused && IsKeyPressed(KEY_ESCAPE))
        {
            app.screen = Screen::Playing;
        }

        // --- 렌더링 ---
        BeginDrawing();
        DrawFrame(app, alpha);
        EndDrawing();
    }

    // 창을 바로 닫아도 진행하던 판의 리플레이는 남긴다
    if (bench == 0 && (app.screen == Screen::Playing || app.screen == Screen::Paused)) SaveReplay(app);

    UnloadAudio();
    UnloadRenderAssets();
    CloseWindow();
    return 0;
}
