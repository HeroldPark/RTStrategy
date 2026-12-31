# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

Minimal **3D** RTS engine starter in C++17 on raylib 5.5, targeting WSL2 Ubuntu (WSLg for the window). The code is split into small modules under `src/`. The build produces the game `rts_starter`, a window-free simulation library `rts_core`, and the unit-test executable `rts_tests`.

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

# Windows용 크로스컴파일 (mingw-w64 설치 필요: sudo apt-get install g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix)
cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw-w64.cmake && cmake --build build-win -j
# Windows 배포 번들 (rts_starter.exe 등) → dist/rts_starter-<ver>-windows-x86_64.zip
bash scripts/package-win.sh
```

- Default build type is `Release` (set in `CMakeLists.txt` when none is given).
- Warnings `-Wall -Wextra -Wshadow` apply only to our targets via the `rts_warnings` INTERFACE library. Don't put them in global flags (raylib would spam). The build is currently warning-free; keep it that way.
- Sources are listed explicitly in `CMakeLists.txt` (no GLOB). Put pure simulation code in `src/core/` and add it to `rts_core`. Window/input/drawing code goes in its domain folder and into `rts_starter`.
- `.vscode/` has tasks (build/test/run/build-debug/package), gdb launch configs, and IntelliSense via `build/compile_commands.json` (`CMAKE_EXPORT_COMPILE_COMMANDS`).
- `scripts/package.sh` builds into a separate `build-release/` (static libstdc++/libgcc, stripped) so the dev `build/` is untouched. Version comes from `project(rts_starter VERSION x.y.z)` in `CMakeLists.txt`. The binary needs the same or newer glibc than the build machine.
- `cmake/toolchain-mingw-w64.cmake` cross-compiles `rts_starter.exe` for Windows (raylib + libstdc++/libgcc all static). `RTS_BUILD_TESTS` defaults to `OFF` when `CMAKE_CROSSCOMPILING` (the normal-variable-before-`option()` pattern in `CMakeLists.txt`, so an explicit `-DRTS_BUILD_TESTS=ON` still wins) — `rts_tests.exe` builds but can't find assets on Windows since `RTS_ASSET_DIR` bakes in the build machine's Linux path. `scripts/package-win.sh` builds the zip bundle; it skips tests (cross-compiled) and assumes the native `build/`'s `ctest` already passed.
- Tests use a tiny in-repo framework (`tests/test_framework.h`: `TEST`, `CHECK`, `CHECK_NEAR`). There is no lint/format configuration.
- Configure errors like "RandR/Xinerama/X Shape headers not found" mean missing X11 dev packages; see the apt command in `README.md` (use `libgl-dev`, not `libgl1-dev`).
- `CMakeLists.txt` sets `CMAKE_POLICY_VERSION_MINIMUM 3.5` on CMake ≥ 4.0 so raylib's bundled GLFW still configures. Keep it.

## Architecture (`src/`)

| File | Contents | Target |
| --- | --- | --- |
| `core/config.h` | all tuning `constexpr`s (namespace `rts`) | header |
| `core/math_util.h`, `core/unit.h` | vector helpers + **coordinate convention** (`ToRay`/`FromRay`, `XY`/`XYZ`/`GroundDistSq`), `Unit`, `RenderPositionOf` | header |
| `core/rules.*`, `core/json.*` | balance data loaded from `rules.json` | `rts_core` |
| `core/visibility.*`, `core/save.*` | fog of war; save/load and replay | `rts_core` |
| `core/command.h` | `Command` (Move/Stop/Hold/Spawn/Remove) | header |
| `core/world.h/.cpp` | `World` (map, unit slots, command queue, minerals), spawn/remove/`Resolve`, supply/train/build checks | `rts_core` |
| `core/tilemap.h/.cpp` | `TileMap` (walls + per-tile elevation `levels`), passability/cliffs (`StepBlocked`)/terrain height (`CornerHeight`, `HeightAt`)/line-of-sight/wall push-out, `ParseMap` | `rts_core` |
| `core/pathfinding.h/.cpp` | A* on tiles with string-pulling | `rts_core` |
| `core/spatial_grid.h/.cpp` | uniform spatial hash (separation, target search) | `rts_core` |
| `core/simulation.h/.cpp` | `SimulateTick`: commands, behaviors, movement, combat, construction, production, victory | `rts_core` |
| `core/ai.h/.cpp`, `core/match.h/.cpp` | computer player; match/sandbox setup | `rts_core` |
| `input/input.h/.cpp`, `input/ui.h/.cpp` | `RtsCamera` (3D orbit) + `ToCamera3D`/`ScreenRayToGround`, selection, control groups, command input; button/minimap layout shared with render | `rts_starter` |
| `render/render.*`, `render/strings.*`, `render/audio.*` | all `Draw*` functions, 3D terrain/unit meshes, HUD, menus; Korean/English translation table (`Tr`); sound effects | `rts_starter` |
| `platform/platform.*`, `platform/settings.*` | window creation + failure fallback; user settings and file I/O | `rts_starter` |
| `main.cpp` | screen state (menu/playing/paused/result), map file load, accumulator loop | `rts_starter` |

Folders map 1:1 to harness domains. Includes are relative to `src/` (`#include "core/unit.h"`): `rts_core` exports `src` as a PUBLIC include dir. Code in `core/` must never include from `input/`, `render/` or `platform/`.

**Coordinate convention — the easiest thing to get wrong here.** World coordinates in the simulation are `Vector3 { x, y, z }` where **`x`, `y` are the ground plane** (identical in meaning to the 2D era: tilemap indexing, A*, formation slots, separation, wall collision and range checks all run on this plane) and **`z` is height** (up is `+z`). raylib's 3D API is y-up, i.e. `{x, z, y}`. Convert with `ToRay()` / `FromRay()` (`core/math_util.h`) **only at the render/camera boundary** — passing simulation coordinates straight into a raylib 3D call compiles fine and silently scrambles the axes. **`core/` must never use raylib's y-up convention.** When a calculation has to ignore height, use `XY(v)`, `XYZ(ground, z)` and `GroundDistSq(a, b)` rather than open-coding it.

**Terrain elevation.** `TileMap` carries a per-tile level (0…`MAX_TILE_LEVEL`) in `levels`; the actual height is a continuous surface built by bilinearly interpolating tile *corner* heights (`CornerHeight` → `HeightAt`), so slopes are smooth. A unit has no height of its own: `SimulateTick` moves it on the ground plane and then snaps `z` to `HeightAt` every tick. A height difference over `MAX_WALKABLE_STEP` between adjacent tiles is a cliff (`StepBlocked`) and must be rejected in **both** A* neighbor expansion and `LineClear` — blocking only one lets units jump cliffs. Climbing costs `SLOPE_COST`× in A*; standing high multiplies `sight` by `HIGH_GROUND_SIGHT` per level (capped at 2 levels). Elevation is game state (passability, pathing cost, visibility), so `levels` is serialized. Changing terrain means bumping `map.version`. An empty/zero-sized `TileMap` and empty `levels` are flat (unit tests).

**`rts_core` must stay window-free.** `core/` code may use raylib *types* (`Vector2`, `Vector3`, `Color`) but must not call window, input, time or random APIs (`GetFrameTime`, `GetTime`, `IsKeyDown`, `GetMousePosition`, `GetRandomValue`, …). That keeps it deterministic and lets `rts_tests` run headless. Presentation side effects belong in the input layer. For example, `UpdateGameInput` enqueues a `Command` and sets the `MoveMarker`.

**Fixed-tick simulation vs. variable-rate rendering.** This split is the core design:
- `main()` accumulates frame time (clamped to `MAX_FRAME_TIME`) and runs `UpdateAi` + `SimulateTick(world, FIXED_DT)` once per 1/20 s (frame time × game speed). Simulation logic must use only `dt`/`FIXED_DT`, never `GetFrameTime()`, so it stays deterministic at 20 Hz regardless of FPS.
- Rendering runs at up to 60 fps and interpolates between `Unit::previousPosition` and `Unit::position` using `alpha = accumulator / FIXED_DT` (`RenderPositionOf`). Any new per-unit visual state that moves must follow the same previous/current pattern. `SimulateTick` has to save `previousPosition` before it moves a unit.
- Camera panning/zoom/rotation, the move-marker timer and the per-unit facing in `RenderCache` are presentation state. They update with frame time, outside the tick loop.
- Terrain meshes, unit models and the screen-space bar list are render-side caches, never game state.

**Frame order in `main()` while playing:** camera input → fixed ticks → `UpdateGameInput` (commands take effect on the *next* tick) → `DrawWorld` inside `BeginMode3D(ToCamera3D(camera, map))` → screen-space bars after `EndMode3D` → `DrawHud` (and menus) in screen space.

**Camera and mouse→world.** The camera is `RtsCamera { focus, distance, yaw, pitch }`, an orbit camera looking down at a point on the ground. It is described in the same z-up coordinates as the simulation; `ToCamera3D(camera, map)` builds the raylib `Camera3D` and is the *single* place that conversion happens, so render and input always share one projection. Mouse input is always converted with `ScreenRayToGround(camera, map, screen, out)` — a ray/terrain intersection — before it touches world state: click picking, drag-box corners, right-click targets and building placement all use it, which is what makes ground hidden behind a hill unclickable. Panning is screen-relative (it accounts for `yaw`); wheel zoom changes `distance` while keeping the ground point under the cursor fixed. Selection hit-testing projects units to screen space and compares in pixels, so it is independent of zoom, and it uses the *interpolated* render position (that's why `alpha` is passed to `UpdateGameInput`). The minimap stays a top-down 2D view; its viewport indicator is a trapezoid because the camera rotates.

**Commands.** Input (and later AI) never mutates units; it calls `EnqueueCommand`. `SimulateTick` applies commands whose `tick <= world.tick` in insertion order, so initial state + command list reproduces a game. Selection and control groups are input-layer state, not part of `Unit`.

**Movement.** A Move command spreads units over formation slots; `queued` appends to `Unit::waypoints` (user goals). `Unit::path` holds computed nav points to the current goal: direct if `LineClear`, else A*. Group moves share one leader path; the rest queue for `MAX_PATHS_PER_TICK`. Separation neighbors are visited in index order (determinism); workers gathering skip separation, `UnitOrder::Hold` units are never pushed. An empty `TileMap` means no obstacles (used by unit tests). **All of this runs on the ground plane only** — height enters as cliffs and slope cost, and `z` is snapped to the terrain afterwards.

**Entities.** Buildings and mines live in the same `World::units` slots as mobile units (`IsStructure`), occupy tiles, and are balanced via `StatsOf(kind)` in `core/unit.h`. `SpawnUnit`/`SpawnStructure` can reallocate the vector: don't hold `Unit*`/`Unit&` across them. Team-stamped commands only affect that team; the AI must act only through commands.

**Who can shoot what.** Three predicates in `core/unit.h` decide combat, and adding a unit kind means revisiting all three: `IsFlying` (can it be hit only by anti-air), `IsArmed` (does it look for targets on its own — the worker is deliberately absent, it only fires on an explicit Attack order), and `CanHitAir` (**only Marine, Fighter and Drone**; a Soldier cannot touch anything airborne). `CanAttack(attacker, victim)` combines them and is checked in **four** places — `FindEnemy` (don't pick it), `Engage` (drop it), `Decide`'s Attack case (discard the order instead of chasing forever) and `ResolveAttacks` (don't damage it). Missing any one of them produces a different flavour of bug: a unit that chases but never fires, or one that refuses to auto-attack yet obeys a manual order.

**Air units.** `IsFlying(kind)` (`core/unit.h`, currently just `Fighter`) is a property of the *kind*, not a balance value, so it is not in `rules.json`. A flier skips pathfinding entirely (`Navigate` goes direct), ignores walls/cliffs/buildings (no `PushOutOfWalls`, skipped by `EjectUnits`, formation slots are not snapped with `NearestPassable`), and rides at terrain height + `FLIGHT_HEIGHT` instead of on the ground. Separation only happens within a layer (`IsFlying(a) != IsFlying(b)` → skip). Because nothing else stops them, `Placed()` clamps fliers inside the map (`InsideMap`) — `IsWall` reports out-of-bounds tiles as *not* walls, so without that a flier simply leaves the map. **Attack range is measured on the ground plane** (`GroundDistanceToBody`), not in 3D — with height included, a soldier (range 60) could never hit a flier at height 110, so ground and air could not fight each other. `DistanceToBody` (3D) stays for "is it actually touching" checks (gather/build). Adding a unit kind also means touching `BuildError`/`TrainError` (both hardcode which kinds are buildable/trainable), `Decide` + `ResolveAttacks` (which kinds are armed), and the renderer's name table / sprite row / model index.

**Drone carriers.** `UnitKind::Carrier` flies, has **no weapon of its own** (`damage` 0 — `ResolveAttacks` skips anything with damage ≤ 0) and carries drones: `Unit::drones` is how many are stowed, and each live `UnitKind::Drone` points back with `Unit::carrier`. "How many does it have" is therefore `DroneTotal` (stowed + launched), which is what `TrainError` caps at `CARRIER_DRONES_MAX`. `UpdateCarriers` (a pass in `SimulateTick`) launches one drone per tick while the carrier has an engage target in range, re-stows drones that come back within `DRONE_DOCK_RANGE` when nobody is fighting, and deletes drones whose carrier is gone. Drones ignore `Unit::order` entirely — `Decide` handles them before the switch (stay inside `DRONE_LEASH` of the carrier, auto-engage, otherwise fly home) — and the input layer refuses to select them. The carrier's production goes through the normal `queue`, but `AdvanceProduction` special-cases it: a finished drone increments `drones` instead of spawning a unit.

**Unit handles.** `World::units` is a slot array with a free list. Loops must skip `!alive`. Anything that keeps a reference across ticks stores a `UnitHandle` (index + generation) and looks it up with `Resolve`; never store raw indices or pointers.

**Window creation fallback.** raylib 5.5 segfaults inside `InitWindow` when `glfwCreateWindow` fails (it calls `GetCurrentMonitor()` with a NULL handle), and `SetConfigFlags` can only add flags, never clear MSAA. So `InitGameWindow` (`platform/platform.cpp`) installs a SIGSEGV handler only around `InitWindow` (`InstallInitCrashHandler`/`OnWindowInitFailure`). On failure with MSAA on, it re-execs `/proc/self/exe` with `RTS_NO_MSAA=1`; otherwise it prints a `--software` hint and exits 1. Keep the handler limited to that window and async-signal-safe.

**SSH X11 forwarding (MobaXterm).** The user runs from MobaXterm, which sets `DISPLAY=localhost:10.0` and `LIBGL_ALWAYS_INDIRECT=1`. Indirect GLX can't create raylib's GL 3.3 core context (`GLXBadFBConfig`, not fixed by MSAA-off or `--software`). The bundled `run.sh` switches to WSLg `DISPLAY=:0` and unsets `LIBGL_ALWAYS_INDIRECT` when `/tmp/.X11-unix/X0` exists. When running the dev build from such a shell, use `DISPLAY=:0 LIBGL_ALWAYS_INDIRECT= ./build/rts_starter`. The VS Code terminal already uses `:0`.

## Conventions

- Code comments and `README.md` are written in Korean. Match that when editing.
- **Never mix the two coordinate conventions** (see Architecture): simulation is z-up with `x`,`y` as the ground plane; raylib 3D is y-up. Every raylib 3D call takes coordinates through `ToRay()`; nothing in `core/` ever does. Drawing something new in the world means wrapping its coordinates in `ToRay`, and any new world-space position field is a `Vector3` in simulation coordinates.
- Map files (`assets/maps/*.txt`): `.` ground, `#` wall, `$` mine (2×2 top-left), `1`/`2` team HQ (3×3 top-left), `a`~`j` flat ground at elevation 0~9 (`.` == `a`). Wall/mine/start tiles are pinned to elevation 0.
- On-screen text defaults to Korean but can be switched to English at runtime (`F10` or the top-right language button, `keys.language`, persisted as `language` in `settings.json`); strings go through the translation table `Tr(Language, const char*)` in `src/render/strings.cpp`, with untranslated text falling back to the Korean original. The HUD font (`assets/fonts/NanumGothic.ttf`, loaded by `LoadRenderAssets` in `render/`) is baked with the glyphs in `assets/fonts/charset.txt` (ASCII + KS X 1001 Hangul + a few symbols); a character outside it renders as `?`. Draw text with the `Text`/`TextWidth` helpers in `render.cpp`, not `DrawText`. Don't subset or modify the font file (OFL reserved font name).
- Sprites, sounds and `charset.txt` are generated by `python3 tools/gen_assets.py`; edit the script, not the outputs.
- The default map is generated too: the terrain in `assets/maps/default.txt` (walls + elevations) comes from `python3 tools/gen_map.py` (fixed seed, noise + cellular automata, 180° rotational symmetry enforced). Edit the script's constants and regenerate; edit the output and the next run overwrites it.
- Runtime assets live in `assets/`; a POST_BUILD step copies them next to the binary and `scripts/package.sh` bundles them. Load them relative to `GetApplicationDirectory()`.
- Balance values (per-kind stats, start resources, AI timing) live in `core/rules.h` with the same defaults in `assets/data/rules.json` (a test checks they match). Engine constants stay in `src/core/config.h`. The README and user manual tables mirror both.
- `core/save.cpp` serializes every field of `World`/`Unit`/`Command`/`AiState`: when adding a field, add it to `Visit` and bump `kVersion` (currently 6; v3 = the 3D switch — `Vector3` positions, `TileMap::levels`; v4 = air units; v5 = drone carriers — `Unit::carrier`/`drones`; v6 = the Marine. v4–v6 each shifted the `UnitKind` values).
- New simulation behavior gets a test in `tests/test_*.cpp`. A test should fail if the behavior is removed: e.g. checking `previousPosition` needs two ticks, because after one tick it still equals the start position.
- Any feature addition or user-visible change (controls, settings, menus, balance) must be reflected in both `README.md` (조작법/튜닝 포인트 표 + dev log) and `docs/5. 사용자 설명서.md` (조작법/설정/게임 방법). Update both before calling the work done; don't let one drift ahead of the other.

## 하네스: RTStrategy 개발

**목표:** 시뮬레이션 · 입력/카메라 · 렌더링/HUD · 빌드/환경 · 문서, 5개 전문 영역에 요청을 정확히 라우팅해 도메인 규칙(고정 틱 결정론, 렌더 보간 계약, 좌표 변환, README 표 동기화)을 매번 다시 파악하지 않고 작업한다.

**트리거:** 이 저장소에서 코드 변경, 버그 수정, 기능 추가, 빌드 문제, 문서화 등 실질적 개발 작업 요청 시 `rtstrategy-dev` 스킬을 사용하라. 단순 질문(코드 설명, 위치 확인 등)이나 한두 줄짜리 사소한 수정은 직접 처리해도 된다(해당 도메인 스킬의 원칙은 준수).

**구성:** `.claude/agents/{simulation,input-camera,rendering,build-ops,docs-writer}.md` + 같은 이름의 `.claude/skills/*/SKILL.md`, 오케스트레이터 `.claude/skills/rtstrategy-dev/SKILL.md`. 도메인별로 파일이 나뉘어 있다(simulation → `src/core/`+`tests/`, input-camera → `src/input/`, rendering → `src/render/`, build-ops → `CMakeLists.txt`·`src/platform/`·`scripts/`·`.vscode/`). 교차 도메인 작업은 계약(필드명/시그니처)을 먼저 정하고, 공유 헤더(`core/unit.h`, `core/config.h`)를 바꾸는 쪽을 먼저 실행한 뒤 나머지를 병렬로 돌릴 수 있다.

**변경 이력:**

| 날짜       | 변경 내용                                                                                             | 대상 | 사유                                           |
| ---------- | ----------------------------------------------------------------------------------------------------- | ---- | ---------------------------------------------- |
| 2026-12-31 | Windows 실행파일 지원: mingw-w64 크로스컴파일 빌드/패키징 명령을 Commands에 추가, `RTS_BUILD_TESTS`가 `CMAKE_CROSSCOMPILING`일 때 기본 OFF임을 명시 | CLAUDE.md | Windows 배포는 처음 추가되는 빌드 대상이라 명령과 전제를 적어 두지 않으면 다음에 또 같은 컴파일 에러(windows.h/raylib.h 재선언 충돌)를 다시 파야 한다 |
| 2026-12-26 | 대공 사격 구분 반영: Architecture에 "Who can shoot what" 절 추가(IsFlying/IsArmed/CanHitAir 세 술어와 CanAttack을 봐야 하는 네 자리) | CLAUDE.md | 네 곳 중 하나만 빠져도 증상이 제각각이라 한 곳에 적어 둔다 |
| 2026-12-26 | 드론 항공모함 반영: Architecture에 "Drone carriers" 절 추가(격납/출격 모델, DroneTotal, UpdateCarriers, 드론은 명령·선택 대상이 아님) | CLAUDE.md | 유닛이 다른 유닛을 소유하는 첫 사례라 규칙을 적어 두지 않으면 다시 추적해야 한다 |
| 2026-12-26 | 공중 유닛(전투기·공항) 추가 반영: Architecture에 "Air units" 절 추가(비행 규칙, 지상 평면 사거리, 유닛 종류를 늘릴 때 같이 고쳐야 하는 자리 목록) | CLAUDE.md | 종류를 추가할 때 빠뜨리기 쉬운 하드코딩 지점이 여러 곳이다 |
| 2026-12-25 | 2D → 3D 전환 반영: Architecture에 좌표 규약(xy=지상 평면, z=높이, `ToRay`/`FromRay`는 렌더 경계 전용)과 지형 고도 절 추가, `Camera2D`/`BeginMode2D`/`GetScreenToWorld2D` 전제 서술을 `RtsCamera`/`BeginMode3D`/`ScreenRayToGround`로 교체, Conventions에 좌표 규약·맵 파일 기호(`a`~`j`)·`kVersion` 3 명시 | CLAUDE.md | 축 규약이 이 저장소에서 가장 틀리기 쉬운 부분 |
| 2026-12-18 | 초기 구성 (5개 에이전트: simulation/input-camera/rendering/build-ops/docs-writer + rtstrategy-dev 오케스트레이터) | 전체 | ../AeroLink 하네스 구조를 본떠 RTStrategy용으로 구축 |
| 2026-12-18 | `src/` 하위를 도메인 폴더(core/input/render/platform)로 분리, 담당 경로 갱신 | 전체 | 폴더 = 에이전트 담당 영역 1:1 |
| 2026-12-25 | 기능 추가/변경 시 README.md와 `docs/5. 사용자 설명서.md`를 모두 갱신하도록 Conventions·docs-writer에 규칙 추가 | CLAUDE.md, docs-writer 에이전트/스킬 | 언어 전환 기능 추가 때 사용자 설명서 갱신이 누락됨 |
| 2026-12-25 | 한글/영어 전환(F10·버튼, `strings.cpp` 번역 표) 반영해 Conventions의 "On-screen text is Korean." 서술 수정 | CLAUDE.md | 사실과 달라진 문장 정정 |
| 2026-12-24 | 단계 6~8(데이터·저장·연출·1.0) 구조에 맞춰 Architecture·Conventions 갱신 | CLAUDE.md, 도메인 스킬 | 로드맵 1.0.0 |
| 2026-12-24 | 단계 2~5(맵·전투·경제·AI) 구조에 맞춰 Architecture 갱신 | CLAUDE.md | 로드맵 0.6.0 |
| 2026-12-24 | 단계 1(명령 큐·핸들) 구조에 맞춰 Architecture·스킬의 함수명 갱신 | CLAUDE.md, simulation/input-camera 스킬 | 로드맵 0.2.0 |
| 2026-12-18 | `main.cpp` 모듈 분리에 맞춰 담당 파일 경로 갱신, simulation에 테스트 작성 의무, 오케스트레이터 병렬 실행 조건 완화 | 전체 | 파일 분리 + `rts_core`/`rts_tests` 도입 |
