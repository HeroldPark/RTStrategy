# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

Minimal RTS engine starter in C++17 on raylib 5.5, targeting WSL2 Ubuntu (WSLg for the window). The code is split into small modules under `src/`. The build produces the game `rts_starter`, a window-free simulation library `rts_core`, and the unit-test executable `rts_tests`.

## Commands

```bash
# Configure + build + run (first configure fetches raylib 5.5 from GitHub via FetchContent; needs network, ~1–2 min)
cmake -B build && cmake --build build -j && ./build/rts_starter

# Rebuild after code changes
cmake --build build -j && ./build/rts_starter

# Clean rebuild
rm -rf build && cmake -B build && cmake --build build -j

# AI-vs-AI soak (crash/determinism/invariants), and 1000-unit benchmark (WSLg needs GALLIUM_DRIVER=d3d12 to use the GPU)
./build/rts_soak 400 assets
GALLIUM_DRIVER=d3d12 ./build/rts_starter --bench 1000

# Unit tests (no window needed)
ctest --test-dir build --output-on-failure
./build/rts_tests                 # per-test output
./build/rts_tests Determinism     # run only tests whose name contains the filter

# Debug build (separate dir, used by VS Code F5)
cmake -B build-debug -DCMAKE_BUILD_TYPE=Debug && cmake --build build-debug -j

# WSLg OpenGL/GLX context errors or blank window → software rendering
LIBGL_ALWAYS_SOFTWARE=1 ./build/rts_starter

# Linux 배포 번들 (runs tests first, aborts on failure) → dist/rts_starter-<ver>-linux-x86_64.tar.gz (+ .sha256), 그리고 ~/rts/로 복사
# (INSTALL_DIR=<path>로 위치 변경, INSTALL_DIR= 로 복사 생략)
bash scripts/package.sh
```

- Default build type is `Release` (set in `CMakeLists.txt` when none is given).
- Warnings `-Wall -Wextra -Wshadow` apply only to our targets via the `rts_warnings` INTERFACE library. Don't put them in global flags (raylib would spam). The build is currently warning-free; keep it that way.
- Sources are listed explicitly in `CMakeLists.txt` (no GLOB). Put pure simulation code in `src/core/` and add it to `rts_core`. Window/input/drawing code goes in its domain folder and into `rts_starter`.
- `.vscode/` has tasks (build/test/run/build-debug/package), gdb launch configs, and IntelliSense via `build/compile_commands.json` (`CMAKE_EXPORT_COMPILE_COMMANDS`).
- `scripts/package.sh` builds into a separate `build-release/` (static libstdc++/libgcc, stripped) so the dev `build/` is untouched. Version comes from `project(rts_starter VERSION x.y.z)` in `CMakeLists.txt`. The binary needs the same or newer glibc than the build machine.
- Tests use a tiny in-repo framework (`tests/test_framework.h`: `TEST`, `CHECK`, `CHECK_NEAR`). There is no lint/format configuration.
- Configure errors like "RandR/Xinerama/X Shape headers not found" mean missing X11 dev packages; see the apt command in `README.md` (use `libgl-dev`, not `libgl1-dev`).
- `CMakeLists.txt` sets `CMAKE_POLICY_VERSION_MINIMUM 3.5` on CMake ≥ 4.0 so raylib's bundled GLFW still configures. Keep it.

## Architecture (`src/`)

| File | Contents | Target |
| --- | --- | --- |
| `core/config.h` | all tuning `constexpr`s (namespace `rts`) | header |
| `core/math_util.h`, `core/unit.h` | vector helpers, `Unit`, `RenderPositionOf` | header |
| `core/rules.*`, `core/json.*` | balance data loaded from `rules.json` | `rts_core` |
| `core/visibility.*`, `core/save.*` | fog of war; save/load and replay | `rts_core` |
| `core/command.h` | `Command` (Move/Stop/Hold/Spawn/Remove) | header |
| `core/world.h/.cpp` | `World` (map, unit slots, command queue, minerals), spawn/remove/`Resolve`, supply/train/build checks | `rts_core` |
| `core/tilemap.h/.cpp` | `TileMap`, passability/line-of-sight/wall push-out, `ParseMap` | `rts_core` |
| `core/pathfinding.h/.cpp` | A* on tiles with string-pulling | `rts_core` |
| `core/spatial_grid.h/.cpp` | uniform spatial hash (separation, target search) | `rts_core` |
| `core/simulation.h/.cpp` | `SimulateTick`: commands, behaviors, movement, combat, construction, production, victory | `rts_core` |
| `core/ai.h/.cpp`, `core/match.h/.cpp` | computer player; match/sandbox setup | `rts_core` |
| `input/input.h/.cpp`, `input/ui.h/.cpp` | camera, selection, control groups, command input; button/minimap layout shared with render | `rts_starter` |
| `render/render.*`, `render/audio.*` | all `Draw*` functions, HUD, menus; sound effects | `rts_starter` |
| `platform/platform.*`, `platform/settings.*` | window creation + failure fallback; user settings and file I/O | `rts_starter` |
| `main.cpp` | screen state (menu/playing/paused/result), map file load, accumulator loop | `rts_starter` |

Folders map 1:1 to harness domains. Includes are relative to `src/` (`#include "core/unit.h"`): `rts_core` exports `src` as a PUBLIC include dir. Code in `core/` must never include from `input/`, `render/` or `platform/`.

**`rts_core` must stay window-free.** `core/` code may use raylib *types* (`Vector2`, `Color`) but must not call window, input, time or random APIs (`GetFrameTime`, `GetTime`, `IsKeyDown`, `GetMousePosition`, `GetRandomValue`, …). That keeps it deterministic and lets `rts_tests` run headless. Presentation side effects belong in the input layer. For example, `UpdateGameInput` enqueues a `Command` and sets the `MoveMarker`.

**Fixed-tick simulation vs. variable-rate rendering.** This split is the core design:
- `main()` accumulates frame time (clamped to `MAX_FRAME_TIME`) and runs `UpdateAi` + `SimulateTick(world, FIXED_DT)` once per 1/20 s (frame time × game speed). Simulation logic must use only `dt`/`FIXED_DT`, never `GetFrameTime()`, so it stays deterministic at 20 Hz regardless of FPS.
- Rendering runs at up to 60 fps and interpolates between `Unit::previousPosition` and `Unit::position` using `alpha = accumulator / FIXED_DT` (`RenderPositionOf`). Any new per-unit visual state that moves must follow the same previous/current pattern. `SimulateTick` has to save `previousPosition` before it moves a unit.
- Camera panning/zoom and the move-marker timer are presentation state. They update with frame time, outside the tick loop.

**Frame order in `main()` while playing:** camera input → fixed ticks → `UpdateGameInput` (commands take effect on the *next* tick) → `DrawWorld` inside `BeginMode2D(camera)` → `DrawHud` (and menus) in screen space.

**Coordinates.** Mouse input is always converted with `GetScreenToWorld2D(mouse, camera)` before it touches world state: click picking, drag-box corners, right-click targets, and zoom-around-cursor all use it. Click padding is in screen pixels and gets divided by zoom. Selection picking uses the *interpolated* render position (that's why `alpha` is passed to `UpdateGameInput`).

**Commands.** Input (and later AI) never mutates units; it calls `EnqueueCommand`. `SimulateTick` applies commands whose `tick <= world.tick` in insertion order, so initial state + command list reproduces a game. Selection and control groups are input-layer state, not part of `Unit`.

**Movement.** A Move command spreads units over formation slots; `queued` appends to `Unit::waypoints` (user goals). `Unit::path` holds computed nav points to the current goal: direct if `LineClear`, else A*. Group moves share one leader path; the rest queue for `MAX_PATHS_PER_TICK`. Separation neighbors are visited in index order (determinism); workers gathering skip separation, `UnitOrder::Hold` units are never pushed. An empty `TileMap` means no obstacles (used by unit tests).

**Entities.** Buildings and mines live in the same `World::units` slots as mobile units (`IsStructure`), occupy tiles, and are balanced via `StatsOf(kind)` in `core/unit.h`. `SpawnUnit`/`SpawnStructure` can reallocate the vector: don't hold `Unit*`/`Unit&` across them. Team-stamped commands only affect that team; the AI must act only through commands.

**Unit handles.** `World::units` is a slot array with a free list. Loops must skip `!alive`. Anything that keeps a reference across ticks stores a `UnitHandle` (index + generation) and looks it up with `Resolve`; never store raw indices or pointers.

**Window creation fallback.** raylib 5.5 segfaults inside `InitWindow` when `glfwCreateWindow` fails (it calls `GetCurrentMonitor()` with a NULL handle), and `SetConfigFlags` can only add flags, never clear MSAA. So `InitGameWindow` (`platform/platform.cpp`) installs a SIGSEGV handler only around `InitWindow` (`InstallInitCrashHandler`/`OnWindowInitFailure`). On failure with MSAA on, it re-execs `/proc/self/exe` with `RTS_NO_MSAA=1`; otherwise it prints a `--software` hint and exits 1. Keep the handler limited to that window and async-signal-safe.

**SSH X11 forwarding (MobaXterm).** The user runs from MobaXterm, which sets `DISPLAY=localhost:10.0` and `LIBGL_ALWAYS_INDIRECT=1`. Indirect GLX can't create raylib's GL 3.3 core context (`GLXBadFBConfig`, not fixed by MSAA-off or `--software`). The bundled `run.sh` switches to WSLg `DISPLAY=:0` and unsets `LIBGL_ALWAYS_INDIRECT` when `/tmp/.X11-unix/X0` exists. When running the dev build from such a shell, use `DISPLAY=:0 LIBGL_ALWAYS_INDIRECT= ./build/rts_starter`. The VS Code terminal already uses `:0`.

## Conventions

- Code comments and `README.md` are written in Korean. Match that when editing.
- On-screen text is Korean. The HUD font (`assets/fonts/NanumGothic.ttf`, loaded by `LoadRenderAssets` in `render/`) is baked with the glyphs in `assets/fonts/charset.txt` (ASCII + KS X 1001 Hangul + a few symbols); a character outside it renders as `?`. Draw text with the `Text`/`TextWidth` helpers in `render.cpp`, not `DrawText`. Don't subset or modify the font file (OFL reserved font name).
- Sprites, sounds and `charset.txt` are generated by `python3 tools/gen_assets.py`; edit the script, not the outputs.
- Runtime assets live in `assets/`; a POST_BUILD step copies them next to the binary and `scripts/package.sh` bundles them. Load them relative to `GetApplicationDirectory()`.
- Balance values (per-kind stats, start resources, AI timing) live in `core/rules.h` with the same defaults in `assets/data/rules.json` (a test checks they match). Engine constants stay in `src/core/config.h`. The README and user manual tables mirror both.
- `core/save.cpp` serializes every field of `World`/`Unit`/`Command`/`AiState`: when adding a field, add it to `Visit` and bump `kVersion`.
- New simulation behavior gets a test in `tests/test_*.cpp`. A test should fail if the behavior is removed: e.g. checking `previousPosition` needs two ticks, because after one tick it still equals the start position.

## 하네스: RTStrategy 개발

**목표:** 시뮬레이션 · 입력/카메라 · 렌더링/HUD · 빌드/환경 · 문서, 5개 전문 영역에 요청을 정확히 라우팅해 도메인 규칙(고정 틱 결정론, 렌더 보간 계약, 좌표 변환, README 표 동기화)을 매번 다시 파악하지 않고 작업한다.

**트리거:** 이 저장소에서 코드 변경, 버그 수정, 기능 추가, 빌드 문제, 문서화 등 실질적 개발 작업 요청 시 `rtstrategy-dev` 스킬을 사용하라. 단순 질문(코드 설명, 위치 확인 등)이나 한두 줄짜리 사소한 수정은 직접 처리해도 된다(해당 도메인 스킬의 원칙은 준수).

**구성:** `.claude/agents/{simulation,input-camera,rendering,build-ops,docs-writer}.md` + 같은 이름의 `.claude/skills/*/SKILL.md`, 오케스트레이터 `.claude/skills/rtstrategy-dev/SKILL.md`. 도메인별로 파일이 나뉘어 있다(simulation → `src/core/`+`tests/`, input-camera → `src/input/`, rendering → `src/render/`, build-ops → `CMakeLists.txt`·`src/platform/`·`scripts/`·`.vscode/`). 교차 도메인 작업은 계약(필드명/시그니처)을 먼저 정하고, 공유 헤더(`core/unit.h`, `core/config.h`)를 바꾸는 쪽을 먼저 실행한 뒤 나머지를 병렬로 돌릴 수 있다.

**변경 이력:**

| 날짜       | 변경 내용                                                                                             | 대상 | 사유                                           |
| ---------- | ----------------------------------------------------------------------------------------------------- | ---- | ---------------------------------------------- |
| 2026-12-18 | 초기 구성 (5개 에이전트: simulation/input-camera/rendering/build-ops/docs-writer + rtstrategy-dev 오케스트레이터) | 전체 | ../AeroLink 하네스 구조를 본떠 RTStrategy용으로 구축 |
| 2026-12-18 | `src/` 하위를 도메인 폴더(core/input/render/platform)로 분리, 담당 경로 갱신 | 전체 | 폴더 = 에이전트 담당 영역 1:1 |
| 2026-12-24 | 단계 6~8(데이터·저장·연출·1.0) 구조에 맞춰 Architecture·Conventions 갱신 | CLAUDE.md, 도메인 스킬 | 로드맵 1.0.0 |
| 2026-12-24 | 단계 2~5(맵·전투·경제·AI) 구조에 맞춰 Architecture 갱신 | CLAUDE.md | 로드맵 0.6.0 |
| 2026-12-24 | 단계 1(명령 큐·핸들) 구조에 맞춰 Architecture·스킬의 함수명 갱신 | CLAUDE.md, simulation/input-camera 스킬 | 로드맵 0.2.0 |
| 2026-12-18 | `main.cpp` 모듈 분리에 맞춰 담당 파일 경로 갱신, simulation에 테스트 작성 의무, 오케스트레이터 병렬 실행 조건 완화 | 전체 | 파일 분리 + `rts_core`/`rts_tests` 도입 |
