# Raylib RTS Starter

C++17 + raylib 5.5로 만든 작은 RTS입니다(1.0.0).
WSL2 Ubuntu + CMake 환경에서 바로 빌드·실행할 수 있습니다.

컴퓨터 상대와 한 판을 할 수 있는 RTS입니다: 광물을 캐고, 건물을 짓고, 병사를 뽑아 적 본진(HQ)을 부수면 이깁니다.

- 고정 틱 시뮬레이션(**20Hz**, `FIXED_DT = 1.0f / 20.0f`)과 렌더링(**최대 60fps**)을 accumulator 패턴으로 분리
- **3D 월드**: 타일마다 고도(0~9)를 갖는 고저차 지형, 절벽(고도차 2 이상은 통행 불가)과 경사(A* 비용 증가), 고지대 시야 보너스
- **3D 궤도 카메라**: 지면의 초점을 비스듬히 내려다보며 수평 회전(`Z`/`C`)·줌, 마우스 지정은 광선-지형 교차라 언덕 뒤가 가려지는 것까지 반영
- 타일 맵(80×60, 기본 맵의 산줄기·들판·바위 지대는 `tools/gen_map.py`가 노이즈로 생성하며 180° 회전 대칭)과 A* 경로탐색, 화면 가장자리 스크롤, 미니맵(고도를 밝기로 표시)
- 전투(자동 공격, 공격 이동, 순찰, 체력바), 경제(채집, 건설, 생산 대기열, 집결 지점, 인구 제한)
- AI 상대(플레이어와 같은 명령만 사용), 메뉴 / 일시정지 / 결과 화면, 게임 속도 조절, AI 대 AI 관전, 10 대 10 샌드박스
- 전장의 안개(지형 표면 위 반투명 덮개), 자체 디자인 3D 유닛·건물 모델(스프라이트는 HUD 초상에만 사용), 효과음, 한글/영어 UI 전환(`F10`, 번역이 없는 문구는 한글로 안전하게 대체)
- 저장/불러오기, 리플레이, 밸런스 파일(`assets/data/rules.json`), 사용자 설정(`~/.config/rts/settings.json`)

**사용자 설명서:** [`docs/5. 사용자 설명서.md`](<docs/5.%20사용자%20설명서.md>)

**개발 환경**

- 역할별 모듈 구조(`src/`): 시뮬레이션은 창 없이 동작하는 `rts_core` 라이브러리로 분리
- 단위 테스트 61개(`ctest`), AI 대 AI 반복 검사(`rts_soak`), 배포 스크립트는 테스트 실패 시 중단
- 컴파일 경고 `-Wall -Wextra -Wshadow`를 우리 코드에만 적용 (현재 경고 0, raylib 내부 경고는 제외)
- VS Code: `Ctrl+Shift+B` 빌드, `F5` gdb 디버깅, `compile_commands.json` 기반 IntelliSense
- 배포: `bash scripts/package.sh` → `dist/*.tar.gz` + `~/rts/` 복사 (MobaXterm 환경도 `run.sh`가 처리)
- Claude Code 하네스(`CLAUDE.md`, `.claude/`): 시뮬레이션·입력/카메라·렌더링·빌드·문서 전문 에이전트

**개발 로드맵:** [`docs/1. 개발 로드맵.md`](<docs/1.%20개발%20로드맵.md>) — 명령 시스템 → 맵·경로탐색 → 전투 → 경제·생산 → AI 상대 → 저장·리플레이 → 연출 → 1.0

**소스 코드 구조:** [`docs/2. 소스 코드 구조-v1.0.0.md`](<docs/2.%20소스%20코드%20구조-v1.0.0.md>) — 모듈·빌드 타깃, 고정 틱 루프, 명령, 시뮬레이션, AI, 안개, 저장/리플레이, 입력·렌더링, 테스트 (스타터 시점: [`v0.1.0`](<docs/2.%20소스%20코드%20구조-v0.1.0.md>))

**단위 테스트 구조:** [`docs/3. 단위 테스트 구조.md`](<docs/3.%20단위%20테스트%20구조.md>) — CMake/CTest 연결, `rts_tests` 이름 필터, `TEST`/`CHECK` 프레임워크 동작, 결정론 테스트

**CMake 빌드 구조:** [`docs/4. CMake 빌드 구조.md`](<docs/4.%20CMake%20빌드%20구조.md>) — configure/build 2단계, 타깃과 PUBLIC/PRIVATE 전파, `CMakeLists.txt` 단계별 해설, 타깃 의존 관계, `build/` 산출물

**지형 비주얼 개선 계획:** [`docs/6. 지형 비주얼 품질 개선 계획.md`](<docs/6.%20지형%20비주얼%20품질%20개선%20계획.md>) — 렌더 경로 진단(텍스처 해상도·조명·초목·대기), A/B/C 단계 개선 사다리, 구현 결과(섀도 맵·AO·하늘/안개·타일 텍스처)와 남은 과제

## 파일 구조

```text
RTStrategy/
├── CMakeLists.txt      # C++17, FetchContent로 raylib 5.5 내려받기, rts_starter 타깃 (버전 지정)
├── README.md
├── assets/
│   ├── data/           # 밸런스 rules.json
│   ├── maps/           # 맵 파일 default.txt (지형은 tools/gen_map.py로 생성)
│   ├── sprites/        # 유닛·건물·광산·타일 그림 (tools/gen_assets.py로 생성)
│   ├── sounds/         # 효과음 WAV (tools/gen_assets.py로 생성)
│   ├── shaders/        # 월드 셰이더 scene.vs/fs(그림자·안개), depth.vs/fs(섀도 맵 깊이 패스)
│   └── fonts/          # NanumGothic.ttf + OFL.txt(라이선스) + charset.txt — 빌드 시 실행 파일 옆으로 복사
├── CLAUDE.md           # Claude Code용 프로젝트 안내 + 개발 하네스 설명
├── .claude/            # Claude Code 하네스 (전문 에이전트/스킬)
├── docs/               # 번호 매긴 설계 문서 (1. 개발 로드맵, 2. 소스 코드 구조, 3. 단위 테스트 구조, 4. CMake 빌드 구조, 5. 사용자 설명서, 6. 지형 비주얼 품질 개선 계획)
├── .clangd             # clangd 설정 (Cursor/VS Code 정의로 이동·자동완성)
├── .vscode/            # VS Code/Cursor 빌드/테스트 작업, F5 디버깅(gdb), 언어 서버 설정
├── cmake/
│   └── toolchain-mingw-w64.cmake  # mingw-w64 크로스컴파일 툴체인 (Windows용 rts_starter.exe)
├── scripts/
│   ├── package.sh      # 테스트 → Linux 배포 번들 생성 → ~/rts로 복사
│   └── package-win.sh  # mingw-w64 크로스컴파일 → Windows 배포 번들(zip) 생성
├── tools/
│   ├── gen_assets.py   # 그림·효과음·글자 목록 생성 (Pillow)
│   ├── gen_map.py      # 기본 맵 지형 생성 (노이즈 + 셀룰러 오토마타, 고정 시드)
│   └── soak.cpp        # rts_soak: AI 대 AI 반복 검사
├── src/                # include는 src/ 기준 경로: #include "core/unit.h"
│   ├── core/           # ── rts_core 라이브러리 (창/입력/시간 API 사용 금지 → 테스트에서 창 없이 실행)
│   │   ├── config.h        # 튜닝 상수
│   │   ├── unit.h          # 개체(유닛/건물/광산), UnitHandle, RenderPositionOf
│   │   ├── command.h       # Command (이동/공격/채집/건설/생산/집결 …)
│   │   ├── world.*         # World(맵 + 개체 슬롯 + 명령 큐), 생성·제거, 인구·건설 조건
│   │   ├── tilemap.*       # 타일 맵, 통행·시야선 판정, 벽 충돌, 맵 파일 해석
│   │   ├── pathfinding.*   # A*
│   │   ├── spatial_grid.*  # 균일 격자 이웃 검색
│   │   ├── simulation.*    # SimulateTick: 명령·행동·이동·전투·건설·생산·승패
│   │   ├── ai.*            # 컴퓨터 플레이어
│   │   ├── match.*         # 대전/샌드박스 시작 상태
│   │   ├── visibility.*    # 전장의 안개
│   │   ├── save.*          # 저장/불러오기, 리플레이
│   │   ├── rules.*         # 유닛·건물 능력치와 시작 값 (rules.json)
│   │   └── json.*          # 작은 JSON 해석기
│   ├── input/
│   │   ├── input.*         # 카메라, 선택, 컨트롤 그룹, 명령 발행
│   │   ├── keys.*          # 바꿀 수 있는 단축키
│   │   └── ui.*            # 버튼·미니맵 배치 (입력과 렌더링이 함께 사용)
│   ├── render/
│   │   ├── render.*        # 지형, 개체, 안개, HUD, 미니맵, 메뉴
│   │   ├── strings.*       # 화면 문구 한글/영어 번역 표 (Tr)
│   │   └── audio.*         # 효과음
│   ├── platform/
│   │   ├── platform.*      # 창 생성 (MSAA 미지원 재시도, 실패 안내)
│   │   └── settings.*      # 사용자 설정, 저장 파일
│   └── main.cpp        # 게임 상태 전환(메뉴/진행/일시정지/결과) + accumulator 루프
└── tests/
    ├── test_framework.h    # 외부 의존성 없는 최소 TEST/CHECK 매크로
    ├── test_helpers.h      # 테스트 공용 헬퍼
    ├── test_simulation.cpp # 이동, separation, 대형, 명령 큐, 핸들, 결정론
    ├── test_gameplay.cpp   # 맵/경로탐색, 전투, 경제/생산, 승패, AI 대 AI
    └── test_data.cpp       # 밸런스 JSON, 저장/리플레이, 전장의 안개
```

> `assets/` 안에는 **생성물**이 있습니다. 그림·효과음·글자 목록은 `python3 tools/gen_assets.py`가, 기본 맵의 지형(`assets/maps/default.txt`의 `#`과 고도)은 `python3 tools/gen_map.py`가 만듭니다.
> 둘 다 **출력물이 아니라 스크립트를 고치고 다시 실행**하세요 — 출력물을 직접 편집하면 다음 실행에서 덮어써집니다.

## 1. 필수 패키지 설치 (WSL2 Ubuntu)

```bash
sudo apt update && sudo apt install -y build-essential cmake git libgl-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxext-dev
```

> **패키지 이름 참고**
>
> - OpenGL 개발 파일은 최신 Ubuntu(20.04 이후)에서 `libgl-dev` 패키지입니다.
>   예전 안내에 자주 보이는 `libgl1-dev`는 현재 Ubuntu에 없는 패키지 이름이라
>   apt가 `Unable to locate package libgl1-dev`로 실패합니다.
> - raylib 5.5에 번들된 GLFW 3.4가 X11용 `X11/extensions/shape.h`를 요구하므로
>   `libxext-dev`를 함께 넣었습니다. (보통 다른 패키지가 끌어오지만 명시해 두면 안전합니다.)
> - WSL2의 GUI(WSLg)는 Windows 11 또는 Windows 10 21H2 이상에서 기본 제공됩니다.

## 2. 빌드 및 실행

`RTStrategy/` 폴더에서:

```bash
cmake -B build && cmake --build build -j && ./build/rts_starter
```

- 첫 `cmake -B build` 때 `FetchContent`가 GitHub에서 **raylib 5.5** 소스를 내려받아
  `build/_deps/`에 함께 빌드합니다. 인터넷 연결이 필요하고, 처음 한 번은 raylib까지
  컴파일하느라 1~2분 정도 걸립니다.
- 코드를 고친 뒤에는 빌드만 다시 하면 됩니다:

  ```bash
  cmake --build build -j && ./build/rts_starter
  ```
- 빌드 산출물을 모두 지우려면 `rm -rf build` 후 다시 빌드하세요.
- 컴파일 경고(`-Wall -Wextra -Wshadow`)는 우리 코드에만 켜져 있습니다. 새 경고가 나오면 고치고 넘어가세요.

### Windows용 크로스컴파일

mingw-w64로 WSL2/Linux에서 바로 `rts_starter.exe`를 만들 수 있습니다 (raylib와 mingw 런타임을 모두 정적 링크해 대상 PC에 DLL 설치가 필요 없습니다).

```bash
sudo apt-get install -y g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix   # 최초 1회
cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw-w64.cmake && cmake --build build-win -j
```

- 결과물은 `build-win/rts_starter.exe`. Wine이 있으면 `wine build-win/rts_starter.exe`로도 확인할 수 있습니다.
- 크로스컴파일에서는 `RTS_BUILD_TESTS` 기본값이 자동으로 `OFF`입니다 (`rts_tests.exe`는 빌드는 되지만 `RTS_ASSET_DIR`이 빌드 머신의 리눅스 경로로 박혀 Windows에서 에셋을 못 찾습니다). 그래도 돌려보려면 `-DRTS_BUILD_TESTS=ON`을 명시하세요.
- Windows 배포 번들: [배포 (Windows 번들)](#7-1-배포-windows-번들) 참고.

### 단위 테스트

시뮬레이션(`rts_core`)은 창 없이 동작하므로 테스트가 창을 띄우지 않습니다.

```bash
cmake --build build -j && ctest --test-dir build --output-on-failure   # 전체
./build/rts_tests                     # 결과를 테스트별로 보기
./build/rts_tests Separation          # 이름에 "Separation"이 들어간 테스트만
```

| 테스트                                      | 확인하는 것                                                        |
| ------------------------------------------- | ------------------------------------------------------------------ |
| `InitialUnits_CountIdsAndNoOverlap`       | 초기 8기, id 1~8, 서로 겹치지 않음                                 |
| `InitialUnits_StayStillWithoutCommands`   | 명령이 없으면 100틱 동안 움직이지 않음                             |
| `Move_ReachesTargetAndStops`              | 목표 도착 후 정지, 도착 후에도 이동 명령 유지                      |
| `Move_SpeedPerTickIsUnitSpeed`            | 한 틱 이동량 = `UNIT_SPEED * FIXED_DT`                           |
| `Move_DoesNotOvershootTarget`             | 한 틱 이동량보다 가까운 목표에 정확히 멈춤                         |
| `Tick_SavesPreviousPositionBeforeMoving`  | 매 틱 `previousPosition` 갱신 (렌더 보간 계약), 2틱 이상 확인    |
| `Separation_PushesOverlappingUnitsApart`  | 겹친 두 유닛이 대칭으로 밀려나고 거리가 줄지 않음                  |
| `Separation_HandlesIdenticalPositions`    | 완전히 같은 좌표에서도 NaN 없이 분리                               |
| `Speed_IsClampedToUnitMaxSpeed`           | separation이 더해져도 틱당 이동량 ≤ `UNIT_MAX_SPEED * FIXED_DT` |
| `SpatialGrid_FindsEveryClosePair`         | 격자 이웃 검색이 전수 검사와 같은 근접 쌍을 중복 없이 찾음         |
| `Command_AppliedOnlyAtItsTick`            | 명령은 발행 틱에만 적용 (넣는 것만으로는 상태 불변)                |
| `Command_PastTickIsClampedToCurrent`      | 지난 틱의 명령은 다음 틱에 적용                                    |
| `MoveCommand_OnlyListedUnitsGetTargets`   | 명령에 적힌 유닛만 목표를 받음                                     |
| `MoveCommand_FormationCenteredAndSpaced`  | 대형 중심 = 클릭 지점, 슬롯 간격 ≥ `FORMATION_SPACING`          |
| `MoveCommand_GroupArrivesWithoutOverlap`  | 8기 그룹 이동 10초 후 모두 슬롯 도착, 겹침 없음                    |
| `Waypoints_VisitedInOrder`                | 경유지를 넣은 순서대로 지나 마지막 지점에 도착                     |
| `Waypoints_PlainMoveReplacesQueue`        | 일반 이동 명령은 경유지를 비우고 새 목표로                         |
| `Waypoints_QueuedMoveOnIdleUnitStartsNow` | 대기 중인 유닛의 경유지 명령은 바로 출발                           |
| `Stop_HaltsAndClearsWaypoints`            | 정지하면 멈추고 경유지 삭제                                        |
| `Hold_IsNotPushedButStopIs`               | 위치 고수 유닛은 밀리지 않고, 정지 유닛은 밀림                     |
| `Handle_InvalidAfterRemoveAndSlotReuse`   | 제거 후 슬롯을 재사용해도 옛 핸들은 무효                           |
| `Command_StaleHandleDoesNotAffectReusedSlot` | 옛 핸들을 담은 명령이 새 유닛에 영향 없음                       |
| `Remove_DeadUnitDoesNotPushOthers`        | 제거된 유닛은 다른 유닛을 밀지 않음                                |
| `Spawn_CreatesSeparatedUnits`             | 500기 생성, 겹침 없음                                              |
| `Determinism_SameCommandListSameResult`   | 같은 명령 목록 → 비트 단위로 같은 결과 (미리 넣기 = 틱마다 넣기)   |

`test_gameplay.cpp` (이름 접두사로 필터: `./build/rts_tests Economy`):

| 접두사 | 확인하는 것 |
| --- | --- |
| `Map_` | 맵 파일 해석과 잘못된 입력 거부, 기본 맵의 모든 광산에 양 팀이 갈 수 있음 |
| `Terrain_` | 유닛의 `z`가 매 틱 지형 표면 높이를 따라감, 절벽은 경로를 막고 경사(고도차 1)는 통과 가능 |
| `Path_` | 벽 우회, 도달 불가 목적지, 틱당 경로 계산 수 제한 |
| `Move_` | 도달 불가·막힌 목적지, 좁은 통로를 그룹이 통과, 밀려도 벽에 들어가지 않음 |
| `Combat_` | 사거리, 쿨다운, 대상 사망 후 재탐색, 공격 이동, 10 대 10 결정론 |
| `Command_` | 다른 팀 유닛은 조종 불가 |
| `Economy_` | 채집·반납, 생산 시간과 비용, 광물·인구 부족, 건설(타일 점유, 일꾼 복귀), 경로 갱신, 집결 지점 |
| `Victory_` / `Ai_` | 본진 파괴 시 승리, AI 대 AI가 끝까지 진행되고 같은 시드면 같은 결과 |
| `Data_` | 배포한 `rules.json`이 기본값과 같음, 값 반영, 잘못된 파일 거부 |
| `Save_` / `Replay_` | 불러온 뒤 진행·리플레이 결과가 원본과 바이트 단위로 같음, 손상된 파일 거부 |
| `Fog_` | 내 주변만 보임, 안 보이는 적은 공격 지정 불가 |

AI 대 AI를 여러 판 돌려 크래시·결정론·불변식(벽 속 유닛, 음수 광물 등)을 검사합니다:

```bash
./build/rts_soak 400 assets      # 약 6분
```

- 테스트가 실제로 버그를 잡는지 시뮬레이션 코드를 일부러 망가뜨려 확인했습니다
  (`previousPosition` 저장 제거, 오버슈트 보정 제거, separation 한쪽만 적용, 속도 제한 약화, 세대 증가·검사 제거, 고수 유닛 밀림, 경유지 유실, 발행 틱 무시, 격자 칸 누락, 경로 계산 제한 해제, 모서리 가로지르기, 벽 충돌 제거, 쿨다운·팀 검사·인구·건설비 누락 → 모두 실패로 검출).
  새 테스트를 쓸 때도 의심되면 같은 방법으로 확인하세요. 예: 이전 틱 값 검사는 첫 틱만 보면 초기값과 같아 저장 누락을 못 잡으므로 2틱 이상 돌립니다.
- 테스트는 `tests/`의 `test_*.cpp`에 `TEST(이름) { CHECK(...); CHECK_NEAR(a, b, eps); }` 형식으로 추가합니다.
- 결정론 테스트(`Determinism_SameCommandListSameResult`)는 같은 명령 목록을 두 가지 방식(처음에 모두 넣기 / 틱마다 넣기)으로 돌려 결과가 비트 단위로 같은지 확인합니다.
  시뮬레이션에 `GetFrameTime()`/`GetRandomValue()` 같은 걸 넣으면 이 테스트가 깨집니다.
- `scripts/package.sh`도 배포 전에 테스트를 돌리고, 실패하면 배포를 중단합니다.

### VS Code

`.vscode/`에 설정이 들어 있습니다. VS Code와 Cursor(WSL 원격) 모두 같은 설정을 씁니다.

**필요한 확장 (WSL 쪽에 설치)**

| 용도                             | Cursor                                                 | VS Code                                               |
| -------------------------------- | ------------------------------------------------------ | ----------------------------------------------------- |
| 정의로 이동(Ctrl+클릭)·자동완성 | `clangd` (`llvm-vs-code-extensions.vscode-clangd`) | `clangd` 또는 `ms-vscode.cpptools` (둘 중 하나만) |
| F5 디버깅 (gdb)                  | `kylinideteam.cppdebug`                              | `ms-vscode.cpptools`                                |

- Cursor에는 Microsoft C/C++ 확장(`ms-vscode.cpptools`)을 설치할 수 없습니다. 그래서 Cursor에서는 clangd를 씁니다.
- clangd 확장은 WSL에 `clangd` 프로그램이 있어야 동작합니다: `sudo apt install -y clangd`
- clangd는 저장소의 `.clangd` 설정에 따라 `build/compile_commands.json`을 읽습니다. 처음 한 번은 `build` 작업(또는 `cmake -B build`)이 필요합니다.
- 설치 후 `Developer: Reload Window`. Ctrl+클릭이 안 되면 `clangd: Restart language server`를 실행하세요.

| 동작        | 방법                                                               |
| ----------- | ------------------------------------------------------------------ |
| 빌드        | `Ctrl+Shift+B` (`build` 작업)                                  |
| 테스트      | 명령 팔레트 → `Tasks: Run Test Task`                            |
| 실행 / 배포 | 명령 팔레트 → `Tasks: Run Task` → `run` / `package`        |
| 디버깅      | `F5` → `rts_starter (Debug)` 또는 `rts_tests (Debug)` (gdb) |

- 디버깅은 별도 `build-debug/`에 Debug 빌드를 만들어 씁니다. 처음 한 번은 raylib를 다시 받아 빌드하느라 1~2분 걸립니다.
- 디버그 실행과 `run` 작업은 `DISPLAY=:0`, `LIBGL_ALWAYS_INDIRECT` 해제 상태로 띄웁니다 (MobaXterm 환경 변수가 섞여도 WSLg 창으로 뜸).
- IntelliSense는 `build/compile_commands.json`을 읽습니다. 처음 한 번 `build` 작업을 돌려야 raylib 헤더를 찾습니다.

### WSLg에서 OpenGL 드라이버 오류가 날 때

창이 뜨지 않거나 OpenGL 관련 오류(예: `GLX`, `failed to create context` 등)가 나면
소프트웨어 렌더링으로 실행해 보세요:

```bash
LIBGL_ALWAYS_SOFTWARE=1 ./build/rts_starter
```

이 방법으로 실행된다면 코드 문제가 아니라 WSLg의 GPU 드라이버 문제입니다.

반대로 느릴 때는 터미널의 `Renderer:` 줄을 보세요. `llvmpipe`면 소프트웨어 렌더링입니다. WSL2에서 GPU를 쓰려면:

```bash
GALLIUM_DRIVER=d3d12 ./build/rts_starter      # 배포 번들의 run.sh는 자동으로 설정
```

## 3. 조작법

| 입력 | 동작 |
| --- | --- |
| 마우스 왼쪽 클릭 / 드래그 | 선택 (드래그는 내 유닛 우선, 유닛이 없으면 건물) |
| Shift + 클릭 / 드래그 | 선택에 추가 (클릭은 토글) |
| 마우스 오른쪽 클릭 | 대상에 따라 이동 / 공격(적) / 채집(광산) / 건설 재개(공사 중 건물). 건물 선택 시 집결 지점 |
| Shift + 오른쪽 클릭 | 경유지 추가 |
| `F` + 왼쪽 클릭 | 공격 이동 (맵 또는 미니맵) |
| `P` + 왼쪽 클릭 | 순찰: 클릭한 지점과 지금 위치 사이를 왕복, 가는 길의 적은 자동 교전 |
| `X` / `H` | 정지 / 위치 고수 |
| `B` / `V` / `N` | 병영 / 보급고 / 공항 건설 (일꾼 선택 후 왼쪽 클릭으로 배치) |
| `Q` / `E` | 생산 (본진: 일꾼, 병영: `Q` 병사 / `E` 해병, 공항: `Q` 전투기 / `E` 항공모함, 항공모함 선택 시 `Q` 드론) |
| `Ctrl` + `1`~`9` / `1`~`9` | 컨트롤 그룹 지정 / 선택 (두 번 누르면 카메라 이동) |
| `W` `A` `S` `D` / 방향키 / 화면 가장자리 | 카메라 이동 (화면에서 보이는 방향 기준이라 회전해도 "위"는 항상 화면 위) |
| `Z` / `C` / 가운데 버튼 드래그 | 화면 수평 회전 (카메라가 초점 둘레를 돈다) |
| 마우스 휠 | 줌 (커서 아래 지점을 유지하며 카메라가 초점에 가까워지거나 멀어짐) |
| 미니맵 왼쪽 / 오른쪽 클릭 | 카메라 이동 / 명령 (보는 영역은 회전 때문에 사각형이 아니라 사다리꼴로 표시) |
| `-` / `=` | 게임 속도 (0.5 ~ 8배) |
| `F5` / `F9` | 빠른 저장 / 불러오기 |
| `F1` / `F3` | 조작법 표시 / 경로 표시 |
| `F10` / 화면 우상단 버튼 | 화면 표시 언어 전환 (한글 ↔ 영어, 모든 화면에서 동작) |
| `Esc` | 모드 취소, 일시정지 |
| `F2` / `Delete` | 샌드박스 전용: 병사 100기 생성 / 선택 유닛 제거 |

선택하면 화면 아래에 정보 패널과 명령 버튼이 나오며, 버튼에 마우스를 올리면 설명이 나옵니다. 단축키는 `~/.config/rts/settings.json`에서 바꿀 수 있습니다.

### 게임 규칙

| 개체 | 비용 | 시간 | HP | 비고 |
| --- | --- | --- | --- | --- |
| 일꾼 | 50 | 8초 | 40 | 광물 8씩 채집, 인구 1 |
| 병사 | 75 | 10초 | 80 | **지상만** 공격. 공격 10 / 1초, 사거리 60, 인구 2 |
| 해병 | 100 | 13초 | 70 | **유일한 대공 지상군.** 공중·지상 모두 공격. 공격 9 / 1.1초, 사거리 110, 인구 2 |
| 전투기 | 125 | 16초 | 70 | **공중 유닛.** 공격 12 / 0.8초, 사거리 90, 속도 230, 시야 340, 인구 3 |
| 드론 항공모함 | 400 | 45초 | 420 | **공중 유닛.** 스스로는 쏘지 않음. 드론 5기를 싣고 나오며 최대 10기, 출격 거리 200, 시야 420, 인구 6 |
| 드론 | 40 | 7초 | 26 | 모함이 내보내는 소형 요격기. 공격 5 / 0.6초, 사거리 50, 인구 0(모함이 대신 냄) |
| 본진(HQ) | — | — | 2000 | 일꾼 생산, 반납, 인구 +10. 모두 잃으면 패배 |
| 병영 | 150 | 25초 | 600 | 병사 · 해병 생산 |
| 공항 | 225 | 35초 | 500 | 전투기 · 드론 항공모함 생산 |
| 보급고 | 100 | 15초 | 300 | 인구 +8 (최대 100) |

- 시작: 본진 1, 일꾼 5, 광물 150. 광산 하나에 2500.
- 병사와 전투기는 대기 중이거나 공격 이동 중일 때 가까운 적을 자동 공격합니다. 일반 이동 중에는 공격하지 않습니다.
- **공중 유닛(전투기)**: 지형을 무시합니다. 경로탐색을 하지 않고 벽·절벽·건물 위를 똑바로 지나가며, 지면이 아니라 지형 위 `FLIGHT_HEIGHT`(110) 높이를 납니다. 지상 유닛과는 서로 밀어내지 않습니다(같은 층끼리만 자리를 다툽니다).
  - **대공 사격은 종류로 갈립니다**(`CanHitAir`): 공중(전투기·드론·항공모함)을 칠 수 있는 것은 **해병·전투기·드론**뿐입니다. 병사는 머리 위로 지나가는 전투기를 아예 표적으로 고르지 않고, 공격 명령을 내려도 받아들이지 않습니다(쫓아다니지 않도록 명령을 버리고 대기로 돌아갑니다). 대신 **공중은 지상을 자유롭게 칩니다** — 대공 없이 지상군만 모으면 일방적으로 맞습니다.
  - 사거리 자체는 높이를 빼고 지상 평면에서만 잽니다. 그래야 해병이 머리 위 전투기를 맞힐 수 있습니다(높이까지 넣으면 비행 고도 110 때문에 사거리 110인 해병도 닿지 않습니다).
  - 고른 전투기는 지면까지 가는 가는 선으로 지상 좌표를 보여 줍니다(그림자만으로는 읽기 어렵습니다).
- **드론 항공모함**: 공항에서 `E`로 뽑습니다. 완성될 때 이미 드론 **5기**를 싣고 나오며, 모함을 고른 뒤 `Q`로 드론을 더 생산해 **최대 10기**까지 채울 수 있습니다(`CARRIER_DRONES_START` / `CARRIER_DRONES_MAX`).
  - 모함 자체는 무기가 없습니다(공격 0). 적이 출격 거리(200) 안에 들어오면 격납고의 드론을 한 틱에 한 기씩 내보내고, 싸울 일이 없어져 드론이 모함에 다시 붙으면 거둬들입니다.
  - 드론은 모함에서 `DRONE_LEASH`(300) 안에서만 움직이고 **따로 선택하거나 명령할 수 없습니다**. 모함이 떨어지면 드론도 함께 사라집니다.
  - 드론이 격추되면 그만큼 빈 자리가 생기므로 다시 생산해 채웁니다. 선택 패널에 `드론 n / 10 (격납 m)`으로 보여 줍니다.
- AI는 5분 이후부터 병력이 모이면 공격합니다(본진 근처에 적이 오면 바로 방어). 병영에서는 **병사 둘에 해병 하나** 꼴로 섞어 뽑고(대공이 없으면 적 공군 앞에서 아무것도 못 합니다), 병영을 다 지은 뒤 공항을 `ai_airfields`(1)개 지어 전투기를 뽑으며, 드론 항공모함도 `ai_carriers`(1)대 굴립니다. 방어·공격 모두 함께 보냅니다.
- 맵은 `assets/maps/default.txt`입니다: `.` 땅, `#` 벽, `$` 광산(2×2의 왼쪽 위), `1`/`2` 본진(3×3의 왼쪽 위), `a`~`j` 고도 0~9인 지면(`.`은 `a`와 같음). 재빌드 후(파일 복사) 반영됩니다.
  - 인접 타일의 고도차가 `MAX_WALKABLE_STEP`(1)을 넘으면 **절벽**이라 그 경계로는 지나갈 수 없고, 경사를 오르내리면 A* 비용이 `SLOPE_COST`(1.6)배 비쌉니다. 높은 곳에 선 개체는 시야가 `HIGH_GROUND_SIGHT`(1.25)배씩 늘어납니다(2단계까지).
  - **기본 맵의 지형은 `tools/gen_map.py`가 생성합니다**(고정 시드라 다시 돌려도 같은 맵). 손으로 찍은 직사각형이 아니라 산줄기와 들판이 이어지는 모양입니다: 장애물(`#`) 524타일(전체의 11%), 열린 칸 4276, 고도 분포는 L0 3038 / L1 472 / L2 272 / L3 230 / L4 264이라 고지대(L>0)가 1238타일 = 열린 칸의 29%, 절벽에 접한 타일 194개입니다.
  - 고도는 **프랙탈 값 노이즈**를 고도 0~4단계로 양자화해 만듭니다. 이때 중간 높이를 좁은 띠로 압축하는 **대비 곡선**(`CONTRAST`)을 끼워 넓은 들과 넓은 고원 사이 전이대만 가파르게 만듭니다 — 부드러운 노이즈를 그냥 양자화하면 어디서나 한 단계씩만 변해 절벽이 아예 생기지 않기 때문이고, 이 곡선 덕분에 산허리에 절벽이 자연스럽게 생깁니다. 장애물은 별도 시드의 노이즈로 씨를 뿌린 뒤 **셀룰러 오토마타**로 다듬어, 삐죽한 돌기와 외톨이 타일을 녹이고 덩어리 가장자리가 울퉁불퉁하게 뭉치게 합니다(손으로 찍으면 벽돌 같은 직사각형이 됩니다).
  - 생성기는 맵 중심 기준 **180° 회전 대칭을 강제**해 파랑(왼쪽 아래)과 빨강(오른쪽 위)의 조건을 똑같이 맞춥니다(장애물·고지대 모두 대칭 위반 0칸, 양 본진에서 걸어서 닿는 칸 수 4268 / 4276으로 동일, 양 진영 모두 광산 8곳 전부 접근 가능). 본진·광산 위치 자체는 정확한 대칭이 아니므로, 그 둘레를 평탄화할 때 각 지점의 180° 짝도 함께 눌러 평탄화 작용 자체를 대칭으로 만듭니다. 본진·광산 둘레는 고도를 누르고 장애물을 비우되(절벽이나 바위에 갇히면 게임이 안 됩니다) 거리에 따라 서서히 올려 인공적인 테두리가 생기지 않게 합니다.
  - 광산(`$`)과 시작점(`1`,`2`) 배치만 기존 맵에서 그대로 가져오고, `#`과 고도는 전부 스크립트가 만듭니다. **`default.txt`를 직접 편집하지 말고** `tools/gen_map.py`의 상수를 고쳐 `python3 tools/gen_map.py`로 다시 생성하세요(직접 편집한 내용은 다음 실행에서 덮어써집니다).
  - 벽·광산·본진 타일의 고도는 0으로 고정입니다.

- 전장의 안개: 내 유닛·건물의 시야 안만 보입니다. 한 번 본 적 건물과 광산은 계속 표시됩니다.
- 비용·HP 등의 값은 `assets/data/rules.json`에서 바꾸며 재빌드 없이(게임 재시작) 반영됩니다. 빌드 폴더의 `build/assets/`가 아니라 원본을 고쳤다면 다시 빌드해야 복사됩니다.

> HUD는 `assets/fonts/NanumGothic.ttf`(SIL OFL 1.1)를 `LoadFontEx`로 32px 아틀라스에 굽고 bilinear 필터로 축소해 그립니다.
> 구울 글자는 `assets/fonts/charset.txt`(ASCII + 한글 2350자 + 기호)입니다. 목록에 없는 글자는 `?`로 나옵니다.

## 4. 코드 읽기 가이드 (`src/`)

0. **좌표 규약** (`core/math_util.h`) — 이 저장소에서 가장 틀리기 쉬운 부분입니다. 시뮬레이션의 월드 좌표는
   `Vector3{x, y, z}`이고 **`x`, `y`가 지상 평면**(2D 시절과 의미가 같습니다 — 타일맵 인덱싱·A*·대형·separation이
   모두 이 평면에서 돕니다), **`z`가 높이**(위가 `+z`)입니다. raylib의 3D API는 y-up이라 `{x, z, y}`로 축이
   다르므로, **렌더/카메라 경계에서만** `ToRay()`/`FromRay()`로 바꿔 넘깁니다. `core/`는 절대 y-up을 쓰지 않습니다.
   높이를 무시해야 하는 계산에는 `XY()`/`GroundDistSq()`를 씁니다.
1. **상수/설정** (`core/config.h`) — `FIXED_DT = 1.0f / 20.0f`, 유닛 속도, separation 강도,
   지형 고도 단계(`TILE_HEIGHT_STEP`), 카메라 거리·각도 등 튜닝 값이 모여 있습니다.
2. **`Unit`과 핸들** (`core/unit.h`, `core/world.*`) — 유닛은 `World::units` 슬롯 배열에 있고,
   제거하면 `alive = false`가 되어 free list를 통해 재사용됩니다. 유닛을 오래 참조하는 곳(선택, 컨트롤 그룹,
   명령)은 `UnitHandle { index, generation }`을 저장하고 `Resolve()`로 조회합니다. 제거할 때마다
   `generation`이 올라가므로 옛 핸들은 `nullptr`이 됩니다. 순회할 때는 `alive`를 확인합니다.
3. **accumulator 패턴** (`main.cpp`) — `main()`에서 프레임 시간을 `accumulator`에 쌓고
   `FIXED_DT`(0.05초)만큼 차면 `SimulateTick()`을 한 번 실행합니다.
   렌더링이 60fps든 144fps든 시뮬레이션은 항상 20Hz로 동일하게 돌아갑니다.
   남은 `accumulator / FIXED_DT` 값(alpha)으로 이전 틱과 현재 틱 사이를 보간해
   유닛을 그리기 때문에 20Hz 시뮬레이션도 화면에서는 부드럽게 움직입니다.
4. **카메라와 좌표 변환** (`input/input.cpp`) — 카메라는 지면의 초점(`focus`)을 비스듬히 내려다보는 궤도
   카메라 `RtsCamera { focus, distance, yaw, pitch }`입니다. 시뮬레이션과 같은 z-up으로 기술하고 그릴 때만
   `ToCamera3D()`로 raylib `Camera3D`(y-up)를 만들어, 렌더와 입력이 똑같은 투영을 씁니다.
   마우스로 월드를 가리키는 모든 입력(이동·공격 이동·순찰·건물 배치·클릭 선택)은 `ScreenRayToGround()`로
   화면 좌표에서 광선을 쏘아 지형과 만나는 지상 좌표를 구하므로, 언덕 뒤에 가려진 곳은 집히지 않습니다.
   드래그 박스와 클릭 판정은 유닛을 화면에 투영해 픽셀로 비교하기 때문에 줌과 무관하게 일정합니다.
5. **이동** (`core/simulation.cpp`, `core/pathfinding.*`, `core/tilemap.*`) — 목적지까지 직선으로 갈 수 있으면 바로 가고,
   아니면 A* 경로를 씁니다. 그룹 이동은 대표 유닛의 경로를 함께 쓰고, 합류할 수 없는 유닛만 틱당
   `MAX_PATHS_PER_TICK`개씩 계산합니다. 격자 이웃 검색으로 겹친 유닛을 밀어내고, 벽에서는 밀어냅니다.
   경로 계산은 지상 평면에서만 하고, 이동이 끝나면 매 틱 그 지점의 지형 높이(`TileMap::HeightAt`)로
   `z`를 맞춰 유닛이 지면에 붙어 다닙니다. 고도차가 `MAX_WALKABLE_STEP`을 넘는 타일 경계(절벽)는
   A* 이웃 확장과 `LineClear` 양쪽에서 막습니다.
6. **명령** (`core/command.h`) — 입력과 AI는 유닛을 직접 바꾸지 않고 `EnqueueCommand()`로 큐에 넣습니다.
   `SimulateTick()`이 발행 틱에 적용하므로 "초기 상태 + 명령 목록"으로 게임이 재현됩니다.
   팀 번호가 붙은 명령은 그 팀의 개체에만 적용됩니다. 선택과 컨트롤 그룹은 `input/`의 상태입니다.
7. **창 생성** (`platform/platform.cpp`) — MSAA 미지원 드라이버면 MSAA 없이 자동 재실행, 그래도 실패하면 안내 후 종료합니다.

## 5. 튜닝 포인트 (`src/core/config.h`)

| 상수                                      | 기본값                  | 의미                             |
| ----------------------------------------- | ----------------------- | -------------------------------- |
| `FIXED_DT`                              | `1.0f / 20.0f`        | 시뮬레이션 틱 간격 (20Hz)        |
| `UNIT_SPEED`                            | `160.0f`              | 기본 이동 속도 (유닛별 값은 `rules.json`) |
| `SEPARATION_SPEED`                      | `120.0f`              | 겹쳤을 때 밀어내는 최대 속도     |
| `SEPARATION_MARGIN`                     | `4.0f`                | 유닛 사이 최소 여유              |
| `FORMATION_SPACING`                     | `UNIT_RADIUS * 2 + 8` | 이동 대형 간격                   |
| `CAMERA_PAN_SPEED`                      | `520.0f`              | 카메라 이동 속도 (기준 거리 기준) |
| `CAMERA_MIN_DIST` / `CAMERA_MAX_DIST` | `260.0f` / `2400.0f` | 줌 범위 = 초점까지의 거리 (시작값 `CAMERA_START_DIST` `900.0f`) |
| `CAMERA_PITCH_DEG` / `CAMERA_FOV_DEG` | `57.0f` / `50.0f`   | 내려다보는 각도(90 = 바로 위) / 시야각 |
| `CAMERA_YAW_SPEED`                      | `100.0f`              | `Z`/`C` 수평 회전 속도 (초당 각도) |
| `WAYPOINT_RADIUS`                       | `UNIT_RADIUS`         | 중간 경유지 통과 판정 반경       |
| `DEBUG_SPAWN_COUNT`                     | `100`                 | `F2` 한 번에 생성하는 유닛 수    |
| `DOUBLE_TAP_TIME`                       | `0.35f`               | 그룹 번호 두 번 누르기 판정(초)  |
| `TILE_SIZE` | `40.0f` | 타일 한 변 |
| `TILE_HEIGHT_STEP` | `26.0f` | 고도 1단계당 월드 높이 |
| `MAX_TILE_LEVEL` | `9` | 맵 파일에 쓸 수 있는 최대 고도 (`a`~`j`) |
| `MAX_WALKABLE_STEP` | `1` | 인접 타일 고도차가 이보다 크면 절벽: 통행 불가 |
| `SLOPE_COST` | `1.6f` | 경사 한 단계를 오르내릴 때 A* 비용 배수 |
| `HIGH_GROUND_SIGHT` | `1.25f` | 고지대 시야 배수 (단계당, 2단계까지) |
| `FLIGHT_HEIGHT` | `110.0f` | 공중 유닛이 지형 위로 떠 있는 높이 |
| `CARRIER_DRONES_START` / `CARRIER_DRONES_MAX` | `5` / `10` | 모함이 싣고 나오는 드론 수 / 격납고 한도 |
| `DRONE_LEASH` / `DRONE_DOCK_RANGE` | `300.0f` / `34.0f` | 드론이 모함에서 떨어질 수 있는 거리 / 다시 실리는 거리 |
| `MAX_PATHS_PER_TICK` | `8` | 틱당 개별 경로 계산 수 |
| `AGGRO_RANGE` | `220.0f` | 적 자동 발견 거리 |
| `MAX_QUEUE` | `5` | 생산 대기열 |
| `MOVE_MARKER_LIFETIME`                  | `1.5f`                | 도착 지점 마커 표시 시간(초)     |

### 화면 연출 (`src/render/render.cpp`)

게임 규칙과 무관한 순수 시각 값이라 `config.h`가 아니라 렌더러 안에 있습니다. 자세한 배경은 [`docs/6. 지형 비주얼 품질 개선 계획.md`](<docs/6.%20지형%20비주얼%20품질%20개선%20계획.md>)를 참고하세요.

| 상수 | 기본값 | 의미 |
| --- | --- | --- |
| `kShadowMapSize` | `2048` | 섀도 맵 한 변 (올리면 그림자가 또렷해지고 느려짐) |
| `kShadowStep` | `256.0f` | 빛 절두체 크기를 끊는 단위 — 줌할 때 그림자 깜빡임 억제 |
| `kShadowTint` | `{0.54, 0.57, 0.65}` | 그늘에서 색에 곱하는 값 (1에 가까울수록 그림자가 옅어짐) |
| `kFogColor` / `kFogMax` | `{0.76, 0.79, 0.81}` / `0.42f` | 거리 안개 색(= 지평선 색) / 가장 먼 곳이 먹는 최대 비율 |
| `kAoStrength` / `kAoContact` | `0.40f` / `0.62f` | 지형 AO 세기 / 절벽·벽 밑동의 밝기 배수 |
| `kTilePixels` / `kTileColumns` | `128.0f` / `22` | 바닥 타일 한 칸의 텍셀 수 / 아틀라스 칸 수 (`tools/gen_assets.py`의 `TILE_PX`·`GROUND_TILES`와 같아야 함) |

채집량·시작 자원·최대 인구·AI 첫 공격 시각 등 게임 규칙 값은 `assets/data/rules.json`에 있습니다(`carry_amount`, `gather_ticks`, `mine_amount`, `start_minerals`, `start_workers`, `max_supply`, `ai_*`, 유닛별 `units`). `ai_airfields`를 `0`으로 두면 AI는 공군을 쓰지 않습니다.

### 기본 맵 지형 (`tools/gen_map.py`)

고치고 `python3 tools/gen_map.py`로 다시 생성합니다. 고정 시드라 같은 값이면 항상 같은 맵이 나옵니다.

| 상수 | 기본값 | 의미 |
| --- | --- | --- |
| `SEED` | `20261225` | 고도 노이즈 시드 (바꾸면 지형 전체가 달라짐) |
| `SCALE` | `16.0` | 큰 지형 하나의 크기(타일) — 클수록 완만 |
| `CONTRAST` | `7.0` | 중간 높이를 좁은 띠로 압축하는 대비 — 클수록 산허리가 가팔라져 절벽이 늘어남 |
| `FIELD_BIAS` | `0.9` | 1보다 작으면 고지대가 늘어남 |
| `LEVELS` | `4` | 최대 고도 단계 (0 = 들, 4 = 산꼭대기) |
| `WALL_FILL` | `0.18` | 노이즈 상위 몇 %를 바위 씨앗으로 삼을지 (0.18 → 벽 약 11%) |
| `WALL_SCALE` | `11.0` | 바위 지대 하나의 크기(타일) |
| `WALL_SMOOTH` | `4` | 셀룰러 오토마타 반복 횟수 (많을수록 둥글게 뭉침) |
| `WALL_CLEAR` | `7.0` | 본진·광산 둘레 이만큼은 바위를 두지 않음 |
| `FLAT_RADIUS` | `5.0` | 본진·광산 둘레 이만큼은 완전한 평지 (바깥으로 `APRON` `2.5`마다 한 단계씩 올라감) |

## 6. 문제 해결

- `RandR headers not found` / `Xinerama headers not found` / `X Shape headers not found` 등
  configure 오류 → 위 필수 패키지 명령으로 X11 개발 패키지를 설치하세요.
- `Unable to locate package libgl1-dev` → 최신 Ubuntu에서는 `libgl-dev`를 사용하세요.
- **MobaXterm 등 SSH X11 포워딩 터미널에서 `GLX: Failed to create context: GLXBadFBConfig`** →
  이런 터미널은 `DISPLAY=localhost:10.0`, `LIBGL_ALWAYS_INDIRECT=1`을 설정합니다. 간접 GLX는 raylib가 요구하는
  OpenGL 3.3 core 컨텍스트를 만들 수 없어 실패합니다(`--software`, MSAA 끄기로도 해결되지 않음).
  배포 번들의 `run.sh`는 WSLg 디스플레이(`/tmp/.X11-unix/X0`)가 있으면 자동으로 `DISPLAY=:0`으로 바꾸고
  `LIBGL_ALWAYS_INDIRECT`를 해제합니다 → 창은 MobaXterm 안이 아니라 Windows 바탕화면에 WSLg 창으로 뜹니다.
  개발 빌드는 `DISPLAY=:0 LIBGL_ALWAYS_INDIRECT= ./build/rts_starter`로 실행하세요. (VS Code 터미널은 기본이 `:0`이라 문제없음)
- `GLXBadFBConfig`가 GPU 드라이버의 4x MSAA 미지원 때문인 경우도 있습니다.
  프로그램이 자동으로 MSAA를 끄고 다시 실행합니다(`Window creation failed with MSAA x4 - restarting without MSAA` 메시지).
  처음부터 MSAA 없이 실행하려면 `RTS_NO_MSAA=1 ./build/rts_starter`.
  (raylib 5.5는 창 생성 실패 시 내부에서 Segmentation fault가 나므로, 창 생성 구간에만 SIGSEGV 핸들러를 걸어 재실행합니다.)
- 실행 시 OpenGL/GLX 오류 또는 빈 창 → `LIBGL_ALWAYS_SOFTWARE=1 ./build/rts_starter`
- 첫 빌드가 오래 걸림 → 정상입니다. raylib 소스 전체를 함께 컴파일하는 첫 빌드만 오래 걸립니다.

## 7. 배포 (Linux 번들)

`RTStrategy/` 폴더에서:

```bash
bash scripts/package.sh
```

결과물:

```text
dist/
├── rts_starter-1.0.0-linux-x86_64.tar.gz         # 배포 파일
├── rts_starter-1.0.0-linux-x86_64.tar.gz.sha256  # 체크섬
└── rts_starter-1.0.0-linux-x86_64/               # 압축 전 폴더 (내용 동일)
    ├── rts_starter     # 실행 파일 (Release, strip)
    ├── assets/         # 폰트·그림·소리·맵·밸런스 (실행 파일 옆에 있어야 함)
    ├── MANUAL.md       # 사용자 설명서
    ├── run.sh          # 실행 스크립트 (--software = LIBGL_ALWAYS_SOFTWARE=1, WSLg :0 자동 전환 / --keep-display)
    └── README.txt      # 버전·빌드 해시·필요 패키지·조작법 안내
```

- 만든 뒤 번들 파일(`rts_starter`, `assets/`, `run.sh`, `README.txt`, `MANUAL.md`)을 **`~/rts/`로 복사**합니다. 바로 `~/rts/run.sh`로 실행할 수 있습니다.
  - 같은 이름의 파일만 덮어쓰고, `~/rts/`에 있는 다른 파일은 지우지 않습니다.
  - 다른 위치로 복사: `INSTALL_DIR=/원하는/경로 bash scripts/package.sh`
  - 복사 없이 `dist/`만 만들기: `INSTALL_DIR= bash scripts/package.sh`
- 개발용 `build/`와 별도로 `build-release/`에 Release 빌드를 만듭니다. 개발 빌드에는 영향이 없습니다.
- raylib는 정적 링크, `libstdc++`/`libgcc`도 `-static-libstdc++ -static-libgcc`로 실행 파일에 포함합니다.
- **버전**은 `CMakeLists.txt`의 `project(rts_starter VERSION 1.0.0 ...)` 값을 씁니다. 새 버전을 배포할 때는 이 숫자만 올리면 파일 이름에 반영됩니다.
  `README.txt`의 빌드 해시는 마지막 git 커밋 기준이므로, 배포 전에 커밋해 두는 것이 좋습니다.
- `build-release/`, `dist/`는 `.gitignore`에 들어 있어 커밋되지 않습니다.

### 받는 PC에서 실행

```bash
tar xzf rts_starter-1.0.0-linux-x86_64.tar.gz
cd rts_starter-1.0.0-linux-x86_64
./run.sh                # 창이 안 뜨거나 OpenGL/GLX 오류가 나면: ./run.sh --software
```

필요 조건:

- **glibc 2.38 이상** (빌드한 환경 기준 — Ubuntu 24.04 이상). glibc는 동적 링크라 빌드 머신보다 오래된 배포판에서는 실행되지 않습니다.
  구형 배포판을 지원하려면 오래된 Ubuntu 컨테이너 안에서 `scripts/package.sh`를 실행해 빌드해야 합니다.
- OpenGL/X11 런타임 라이브러리 (GLFW가 실행 시 동적으로 불러옵니다):

  ```bash
  sudo apt install -y libgl1 libgl1-mesa-dri libx11-6 libxrandr2 libxinerama1 libxcursor1 libxi6 libpulse0
  ```
- WSL2라면 WSLg (Windows 11 또는 Windows 10 21H2 이상)

### 7-1. 배포 (Windows 번들)

`RTStrategy/` 폴더에서(mingw-w64 설치 필요, 위 [Windows용 크로스컴파일](#windows용-크로스컴파일) 참고):

```bash
bash scripts/package-win.sh
```

결과물:

```text
dist/
├── rts_starter-1.0.0-windows-x86_64.zip         # 배포 파일
├── rts_starter-1.0.0-windows-x86_64.zip.sha256  # 체크섬
└── rts_starter-1.0.0-windows-x86_64/            # 압축 전 폴더 (내용 동일)
    ├── rts_starter.exe  # 실행 파일 (정적 링크, strip)
    ├── assets/          # 폰트·그림·소리·맵·밸런스 (실행 파일 옆에 있어야 함)
    ├── MANUAL.md        # 사용자 설명서
    └── README.txt       # 버전·빌드 해시·실행 방법·백신 경고 안내
```

- `build-win/`이 이미 configure되어 있으면 그대로 재사용하고, 없으면 `cmake/toolchain-mingw-w64.cmake`로 새로 configure합니다.
- 테스트는 크로스컴파일이라 이 스크립트에서 돌리지 않습니다. 배포 전에 네이티브 `build/`에서 `ctest --test-dir build --output-on-failure`가 통과했는지 따로 확인하세요.
- 받는 쪽은 압축을 풀고 `rts_starter.exe`를 더블클릭(또는 실행)하면 됩니다. 서명되지 않은 실행 파일이라 SmartScreen/백신 경고가 뜰 수 있습니다(`README.txt`에 안내).

## 8. 데이터 저장 (DB) 방침

**DB를 사용하지 않고 파일로 저장합니다.** 한 PC에서 실행하는 게임이라 DB를 넣으면 설치·배포 요구사항만 늘어납니다.
현재 파일: 밸런스 `assets/data/rules.json`, 설정 `~/.config/rts/settings.json`, 저장/리플레이 `~/.local/share/rts/`.

### 저장이 필요해질 때 권장 방법

| 필요해지는 기능                         | 권장 방법                                                                                                                                                                                              |
| --------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| 유닛·건물 능력치 같은 게임 데이터 정의 | JSON 같은 데이터 파일 (`assets/data/units.json` 등)                                                                                                                                                  |
| 게임 저장 / 불러오기                    | 저장 파일 하나 (JSON 또는 바이너리)                                                                                                                                                                    |
| 사용자 설정 (해상도, 키 설정, 음량)     | 설정 파일 (`~/.config/rts/settings.json` 등)                                                                                                                                                         |
| 리플레이                                | 플레이어가 내린 **명령만** 기록한 파일. 시뮬레이션은 같은 입력이면 항상 같은 결과가 나오므로(`Determinism_SameCommandListSameResult` 테스트로 확인 중) 명령만 다시 돌리면 게임이 그대로 재현됩니다. |
| 전적·통계를 많이 쌓고 검색             | 이때 처음으로 **SQLite** 고려 — 파일 하나짜리 DB라 서버가 필요 없고 배포 번들에 함께 넣을 수 있습니다.                                                                                          |
| 온라인 멀티플레이·계정·랭킹           | 게임이 아니라 별도 서버 쪽에서 DB(PostgreSQL 등) 사용                                                                                                                                                  |

### 순서

1. 실제로 저장할 것이 생기면 **파일**로 시작합니다. 대부분의 PC 게임은 이 단계로 충분합니다.
2. 파일로 감당하기 어려울 만큼 기록이 쌓이고 검색이 필요해지면 **SQLite**를 붙입니다.
3. 서버형 DB는 온라인 기능을 만들 때만 필요합니다.

### 지금부터 지킬 것

- 게임 상태는 `src/core/`의 단순한 데이터 구조체로 유지하고, 그리기·창 관련 정보를 섞지 않습니다.
  그래야 나중에 저장/불러오기와 리플레이를 붙이기 쉽습니다. (현재 구조가 이미 이렇게 되어 있습니다.)
- 시뮬레이션의 결정론(같은 입력 → 같은 결과)을 깨지 않습니다. 리플레이와 이후 멀티플레이의 전제 조건입니다.

# github

```
ubuntu@ShanePark:~/.ssh$ ssh-keygen -t ed25519 -C "heroldpark@gmail.com" -f ~/.ssh/id_ed25519_rts
ubuntu@ShanePark:~/.ssh$ cat id_ed25519_rts.pub
ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAILqzaI98mQAKppSgY72sKrkbemA2HBMeH3BY0Obm01iV heroldpark@gmail.com

=> https://github.com/HeroldPark/RTStrategy/settings/keys 에서 등록

1. GitHub 로그인 → 우측 상단 프로필 클릭 → Settings
2. 좌측 메뉴 SSH and GPG keys 선택 → New SSH key 클릭
3. Title에 식별용 이름(예: RTStrategy-Key) 입력
4. Key에 복사한 id_ed25519_rts.pub 내용 붙여넣기 후 Add SSH key 클릭

ubuntu@ShanePark:~/.ssh$ cat config
.......
Host git-rts
    HostName github.com
    User git
    IdentityFile ~/.ssh/id_ed25519_rts
    IdentitiesOnly yes
.......

git remote add origin git@git-rts:HeroldPark/RTStrategy.git
git remote -v
```

# 2026-12-18

- 최초 프로젝트 생성
- Linux 배포 번들 스크립트 추가 (`bash scripts/package.sh` → `dist/rts_starter-<버전>-linux-x86_64.tar.gz`), 프로젝트 버전 0.1.0 지정
- `build/`, `build-release/`, `dist/` gitignore 처리
- README에 "7. 배포 (Linux 번들)" 섹션 추가, 파일 구조에 scripts/·CLAUDE.md·.claude/ 반영
- 배포 스크립트가 번들을 `~/RTStrategy/`로 복사하도록 변경 (`INSTALL_DIR`로 위치 변경 가능)
- 배포 파일 복사 위치를 `~/rts/`로 변경
- GLXBadFBConfig(MSAA 미지원 드라이버)로 창 생성 시 Segmentation fault 나던 문제 수정: MSAA 없이 자동 재실행, 그래도 실패하면 `--software` 안내 후 종료 (`RTS_NO_MSAA=1`로 MSAA 끄기 가능)
- MobaXterm(SSH X11 포워딩: `DISPLAY=localhost:10.0`, `LIBGL_ALWAYS_INDIRECT=1`)에서 GLXBadFBConfig로 실행 안 되던 문제 대응: `run.sh`가 WSLg `DISPLAY=:0`으로 자동 전환 (`--keep-display`로 해제)
- `src/main.cpp`를 모듈로 분리 (config/math_util/unit/simulation/input/render/platform), 동작 변경 없음 — `IssueMoveCommand`는 마커를 직접 설정하지 않고 bool만 반환
- 창 없이 도는 시뮬레이션 라이브러리 `rts_core` + 단위 테스트 `rts_tests` 14개 추가 (`ctest --test-dir build`), 배포 스크립트가 테스트 실패 시 중단
- 우리 타깃에만 `-Wall -Wextra -Wshadow` 경고 적용 (현재 경고 0)
- VS Code 설정 추가: 빌드/테스트/실행/배포 작업, F5 gdb 디버깅(`build-debug/`), `compile_commands.json` 기반 IntelliSense
- README에 개발 환경 요약, 단위 테스트 목록·검증 방법(코드를 일부러 망가뜨려 테스트 실패 확인) 기록
- `src/` 하위를 도메인 폴더로 분리: `core/`(rts_core: config·math_util·unit·simulation), `input/`, `render/`, `platform/` — include는 `src/` 기준 경로(`#include "core/unit.h"`)
- README에 "8. 데이터 저장 (DB) 방침" 추가: 현재 DB 불필요, 저장이 필요해지면 파일 → SQLite → (온라인 시) 서버 DB 순서로 도입
- 개발 로드맵 작성: `docs/1. 개발 로드맵.md` (0.2.0 명령 시스템 ~ 1.0.0 안정화, 단계별 작업·담당 에이전트·완료 기준)
- Cursor에서 Ctrl+클릭(정의로 이동)이 안 되던 문제: Cursor WSL 서버에 C++ 언어 확장이 없었음 → clangd 사용으로 설정(`.clangd`, `.vscode/settings.json`, 추천 확장 갱신)
- HUD 폰트를 raylib 기본 비트맵 폰트에서 Noto Sans Regular(TTF, `assets/fonts/`)로 변경: `LoadFontEx` 32px + bilinear 필터, 로드 실패 시 기본 폰트로 대체. 빌드/배포 번들에 `assets/` 복사, 조작법 패널을 키/설명 두 열로 정렬
- 소스 코드 레벨 설명 문서 작성: `docs/2. 소스 코드 구조-v0.1.0.md` (모듈·타깃, accumulator 루프, 렌더 보간, SimulateTick 3단계, 입력 좌표 규칙, 렌더링, 창 생성 대처, 테스트 14개, 트레이드오프·튜닝 상수)

# 2026-12-21

- `docs/2. 소스 코드 구조-v0.1.0.md`에 부록 A(틱·보간·alpha 계산) 추가, 단위 테스트 구조 문서 작성: `docs/3. 단위 테스트 구조.md` (CMake/CTest 연결, 이름 필터, 테스트 자동 등록, Determinism 테스트)
- CMake 빌드 구조 설명 문서 작성: `docs/4. CMake 빌드 구조.md` (configure/build 2단계, 타깃·PUBLIC/PRIVATE/INTERFACE, `CMakeLists.txt` 단계별 해설, 의존 관계도, `build/` 산출물)

# 2026-12-24

- 로드맵 단계 1(0.2.0) 완료: 명령 큐(`core/command.h`, `core/world.*`) 도입 — 입력은 명령만 넣고 `SimulateTick`이 발행 틱에 적용. 선택은 `Unit`에서 입력 계층의 핸들 목록으로 이동
- `UnitHandle`(index + generation), 유닛 제거·슬롯 재사용 추가
- 경유지(Shift+우클릭, 경로 표시), 정지(`X`)·위치 고수(`H`) — `S`는 카메라 이동이라 피함, 컨트롤 그룹(Ctrl+1~9), 유닛 생성/제거(`F2`/`Delete`)
- separation 이웃 검색을 균일 격자(`core/spatial_grid.*`)로 변경 (O(n²) → O(n))
- HUD에 틱당 시뮬레이션 시간·유닛 수 표시. 508기에서 평균 0.2~0.4ms (목표 2ms 이하)
- 단위 테스트 14개 → 25개, 결정론 테스트를 "명령 목록 → 결과" 형태로 변경
- 로드맵 단계 2(0.3.0): 타일 맵·맵 파일(`assets/maps/default.txt`), A* 경로탐색(그룹은 대표 경로 공유, 틱당 계산 수 제한), 벽 충돌, 가장자리 스크롤·카메라 경계, 미니맵, 경로 표시(F3)
- 로드맵 단계 3(0.4.0): 팀·체력·공격, 자동 공격·공격 지정·공격 이동(`F` — `A`는 카메라 이동이라 피함), 체력바, 10 대 10 샌드박스
- 로드맵 단계 4(0.5.0): 광물 채집, 건설(병영·보급고), 생산 대기열, 집결 지점, 인구 제한, 선택 패널과 명령 버튼
- 로드맵 단계 5(0.6.0): 메뉴·일시정지·결과 화면, 승패 판정, AI 상대(같은 명령 큐 사용), 게임 속도 조절, AI 대 AI 관전
- 성능: 기본 맵에서 500기 이동 시 틱 평균 0.9~1.2ms (이동 명령을 적용하는 틱만 최대 13ms)
- 단위 테스트 25개 → 49개. 3~5단계 버전은 따로 배포하지 않고 0.6.0으로 한 번에 묶음
- 로드맵 단계 6(0.7.0): 밸런스를 `assets/data/rules.json`으로 분리, 사용자 설정 파일, 빠른 저장/불러오기(`F5`/`F9`), 명령 로그 리플레이
- 로드맵 단계 7(0.8.0): 8방향 스프라이트·건물·지형 그림과 효과음(`tools/gen_assets.py`), 한글 UI(나눔고딕으로 교체), 전장의 안개, 정보 패널·툴팁
- 로드맵 단계 8(1.0.0): 벽 통과 검사(`LineClear`) 최적화로 500기 명령 틱 9.6~13.4ms → 2.2~3.5ms. 1000기 59.7 FPS·틱 평균 1.9ms(GPU). `rts_soak` 400판 실패 0. 사용자 설명서 추가, `run.sh`가 WSL GPU 드라이버 지정
- 단위 테스트 49개 → 57개. 6~8단계는 따로 배포하지 않고 1.0.0으로 묶음
- 소스 코드 구조 문서 1.0.0 판 작성: `docs/2. 소스 코드 구조-v1.0.0.md`. 건물 배치 시 광물 부족 문구가 영어로 남아 있던 것 수정
- `F` 공격 이동 상태에서 미니맵을 클릭하면 명령 없이 화면만 이동하던 문제 수정

# 2026-12-25

- 한글/영어 화면 표시 언어 전환 추가: 단축키 `F10`(재배치 가능, `keys.language`)과 화면 우상단 고정 버튼(메뉴·일시정지·결과·플레이 중 모든 화면에서 클릭 가능)으로 즉시 전환. 번역 표는 `src/render/strings.cpp`의 `Tr(Language, const char*)`이며, 등록 안 된 문구는 한글 원문으로 안전하게 대체
- 선택한 언어는 `~/.config/rts/settings.json`의 `language`(`"ko"`/`"en"`)에 저장되어 재실행해도 유지됨
- "순찰" 명령 추가: 명령 패널의 **순찰** 버튼 또는 단축키 `P`(`keys.patrol`, 재배치 가능)를 누른 뒤 지점을 왼쪽 클릭하면, 그 지점과 명령을 내린 자리 사이를 끝없이 왕복(`UnitOrder::Patrol`). 왕복 중 `AGGRO_RANGE` 안에 적이 들어오면 공격 이동처럼 자동 교전하고, 처리 후 순찰을 이어감. 선택한 순찰 유닛은 왕복 구간을 하늘색 선으로 표시. `F1` 도움말에 안내 줄 추가. 저장 파일 버전 상향(`kVersion` 1 → 2, `Unit`에 `patrolA`/`patrolB`/`patrolForward` 추가) — 이전 버전 저장 파일은 기존과 같이 호환되지 않음
- **2D에서 완전한 3D로 전환.** 월드 좌표를 `Vector2` → `Vector3`로 바꾸고 좌표 규약을 못박음: **`x`, `y` = 지상 평면**(2D 시절과 의미 동일 — 타일맵 인덱싱·A*·대형·separation이 모두 이 평면에서 돈다), **`z` = 높이**. raylib 3D API는 y-up이라 렌더/카메라 경계에서만 `ToRay()`/`FromRay()`(`src/core/math_util.h`)로 축을 바꾸고, `core/`는 y-up을 절대 쓰지 않음
- 지형 고도 도입: 타일마다 0~`MAX_TILE_LEVEL`(9) 단계를 갖고(`TileMap::levels`), 실제 높이는 타일 꼭짓점 높이(`CornerHeight`)를 이중선형 보간한 연속면(`HeightAt`)이라 경사가 부드러움. 유닛은 매 틱 이동 후 그 지점 지형 높이로 `z`가 맞춰져 지면에 붙어 다님. 고도 1단계당 월드 높이는 `TILE_HEIGHT_STEP`(26)
- 절벽과 경사: 인접 타일 고도차가 `MAX_WALKABLE_STEP`(1)을 넘으면 절벽이라 그 경계로 통행 불가(`TileMap::StepBlocked`) — A* 이웃 확장과 `LineClear` 양쪽에서 막음. 경사를 오르내리면 A* 비용이 `SLOPE_COST`(1.6)배. 높은 곳에 선 개체는 시야가 `HIGH_GROUND_SIGHT`(1.25)배씩 늘어남(2단계까지 반영)
- 카메라를 `Camera2D` → `RtsCamera`(지면 초점을 비스듬히 내려다보는 3D 궤도 카메라: `focus`/`distance`/`yaw`/`pitch`)로 교체. 그릴 때만 `ToCamera3D`로 raylib `Camera3D`를 만들어 렌더와 입력이 같은 투영을 씀. WASD·방향키·가장자리 패닝은 화면 기준으로 돌고, 휠 줌은 커서 아래 지점을 유지. 새 조작 `Z`/`C`로 화면 수평 회전(가운데 마우스 버튼 드래그로도 가능, `keys.rotate_left`/`keys.rotate_right`로 재배치 가능)
- 마우스로 월드를 가리키는 모든 입력(이동·공격 이동·순찰·건물 배치·클릭 선택)을 광선-지형 교차(`ScreenRayToGround`)로 변경해 언덕 뒤가 가려지는 것까지 맞음. 선택 판정은 화면 투영 기준(픽셀)이라 줌과 무관하게 일정
- 렌더링: 월드를 `BeginMode3D`로 그림. 지형은 높이장에서 만든 메시(실제 지형이 바뀔 때만 재생성해 캐시), 벽은 솟은 덩어리, 유닛·건물은 3D 입체. 유닛 모델은 이 프로젝트의 자체 디자인(운반기 = 궤도+집게 작업기, 강습 보병 = 각진 장갑+배낭+헬멧). 체력바·진행 막대는 화면 공간으로 투영해 줌과 무관하게 읽히고, 선택 고리·경로선·집결선은 지형을 타고 가며, 전장의 안개는 지형 표면 위 반투명 덮개(규칙은 2D와 동일). HUD·메뉴·미니맵은 화면 공간 2D 그대로이고, 미니맵은 고도를 밝기로 표시하며 "보는 영역"은 회전 때문에 사다리꼴. 선택 패널에 서 있는 타일의 `고도 N` 표시 추가
- 맵 파일에 고도 표기 추가: 기존 `.` 땅, `#` 벽, `$` 광산, `1`/`2` 시작 위치에 더해 `a`~`j` = 고도 0~9인 지면(`.`은 `a`와 같음). 벽·광산·시작 위치 타일은 고도 0 고정
- 새 상수(`src/core/config.h`): `TILE_HEIGHT_STEP`, `MAX_TILE_LEVEL`, `MAX_WALKABLE_STEP`, `SLOPE_COST`, `HIGH_GROUND_SIGHT`, `CAMERA_FOV_DEG`, `CAMERA_PITCH_DEG`, `CAMERA_MIN_DIST`, `CAMERA_MAX_DIST`, `CAMERA_START_DIST`, `CAMERA_YAW_SPEED`. 삭제: `CAMERA_MIN_ZOOM`, `CAMERA_MAX_ZOOM`
- 저장 포맷 `kVersion` 2 → 3 (위치가 `Vector3`, `TileMap`에 `levels` 추가) — 이전 저장/리플레이 파일은 기존과 같이 호환되지 않음
- 단위 테스트 57개 → 61개 (`Terrain_UnitRidesTheGroundSurface`, `Terrain_CliffBlocksPathButRampDoesNot`, 순찰 2개). 성능: 310기 59.1fps, 1000기 약 57fps (Intel HD 620)
- 기본 맵(`assets/maps/default.txt`, 80×60)에 고도 지형 배치 — 그동안 고도 기능은 있어도 기본 맵이 평지라 3D 지형의 이점이 드러나지 않던 문제 해소. 세 종류 모두 고도 2(평지와 2단계 차이라 경사로 없이는 넘을 수 없는 것이 절벽이 되는 원리): ① 각 진영의 **전진 고지대** 12×7 — 본진 앞을 내려다보는 방어 거점, 적 쪽을 향한 한 변에만 경사로 ② 가운데 **쟁탈 고지대** 13×9 — 양쪽에서 각각 하나씩 올라오는 경사로가 있어 먼저 올라서는 쪽이 넓은 시야를 얻음 ③ **절벽 능선** 15×3 — 경사로가 없어 아예 올라갈 수 없는 자연 장벽, 넓은 평지를 갈라 길목을 만듦. 벽·광산·시작점은 그대로 고도 0
- 지형 배치는 맵 중심 기준 **180° 회전 대칭**(위반 0칸)이라 파랑(왼쪽 아래)·빨강(오른쪽 위)의 조건이 완전히 같음: 양 본진에서 걸어서 닿는 칸 수 4290으로 동일, 고지대 4곳은 양 진영에서 100% 도달 가능(경사로 작동), 절벽 능선 2곳은 양쪽 모두 0% 도달(의도대로 통행 불가). 코드 변경 없음(데이터 파일만 수정) — 단위 테스트 61개 전부 통과(`Map_DefaultIsConnected`가 양 본진 → 모든 광산 경로를 검사), AI 대 AI 소크 3판 실패 0건(절벽이 포함된 경로탐색에서 크래시·불변식 위반 없음)
- 위 두 항목의 **손으로 찍은 직사각형 배치(전진/쟁탈 고지대, 절벽 능선)를 걷어내고 지형 전체를 노이즈 생성으로 교체** — 직사각형은 화면에서 벽돌처럼 보여 자연 지형으로 읽히지 않던 문제 해소. 새 스크립트 `tools/gen_map.py`가 `assets/maps/default.txt`의 `#`과 고도를 만들고(고정 시드 → 같은 맵이 재현됨), 광산(`$`)과 시작점(`1`,`2`) 배치만 기존 맵에서 그대로 가져옴. 이제 셀 수 있는 개별 지형이 아니라 산줄기와 들판이 이어지는 모양
- 생성 방식: 고도는 **프랙탈 값 노이즈**를 0~4단계로 양자화하되, 중간 높이를 좁은 띠로 압축하는 대비 곡선(`CONTRAST` 7.0)을 끼워 넓은 들과 넓은 고원 사이 전이대만 가파르게 만듦 — 부드러운 노이즈를 그냥 양자화하면 어디서나 한 단계씩만 변해 절벽이 아예 안 생기기 때문이며, 이 곡선이 산허리에 절벽을 자연스럽게 만든다. 장애물은 별도 시드(`WALL_SEED`)의 노이즈로 씨를 뿌린 뒤 **셀룰러 오토마타**(`WALL_SMOOTH` 4회)로 다듬어 돌기와 외톨이 타일을 녹이고 덩어리 가장자리를 울퉁불퉁하게 뭉침. **180° 회전 대칭을 강제**하며, 본진·광산 위치 자체는 정확한 대칭이 아니라 그 둘레를 평탄화할 때 각 지점의 180° 짝도 함께 눌러 평탄화 작용 자체를 대칭으로 만듦. 본진·광산 둘레는 고도를 누르고 장애물을 비우되(절벽·바위에 갇히면 게임이 안 됨) 거리에 따라 서서히 올려 인공적인 테두리가 안 생기게 함
- 실측: 장애물 524타일(전체의 11%, 대칭 위반 0), 열린 칸 4276, 고도 분포 L0 3038 / L1 472 / L2 272 / L3 230 / L4 264 → 고지대(L>0) 1238타일 = 열린 칸의 29%(대칭 위반 0), 절벽 접촉 타일 194. 양 본진에서 걸어서 닿는 칸 4268 / 4276(각각 100%)으로 동일하고, 광산 접근도 양 진영 8/8. 코드 변경 없음(데이터 파일 + 생성 스크립트) — 단위 테스트 63개 전부 통과
- 맵도 생성물이 됨: `assets/maps/default.txt`를 직접 편집하지 말고 `tools/gen_map.py`의 상수(`SEED`, `SCALE`, `CONTRAST`, `FIELD_BIAS`, `LEVELS`, `WALL_FILL`, `WALL_SCALE`, `WALL_SMOOTH`, `WALL_CLEAR`, `FLAT_RADIUS`)를 고쳐 다시 생성한다(스프라이트·효과음의 `tools/gen_assets.py`와 같은 규칙). README 튜닝 포인트에 상수 표 추가
- 지형/맵 비주얼 품질 개선 계획 문서 작성: `docs/6. 지형 비주얼 품질 개선 계획.md` (계획 단계, 코드 변경 없음). 상용 FPS 화면과의 격차는 렌더링 기술보다 아트 자산과 카메라 거리에서 온다는 진단 아래, 현재 렌더 경로의 실측 격차(타일 텍스처 1 texel/월드단위·회색조만, 그림자/AO/대기 없음, 초목 단일 병합 메시라 LOD 불가, 셰이더 미사용)를 정리하고 개선 사다리를 A(셰이더 없이: AO 굽기·하늘/안개·텍스처 해상도)/B(셰이더: 섀도 맵·삼평면 절벽·포스트 FX)/C(자산·맵 파이프라인: 인스턴싱·인공 구조물·외부 glTF)로 나눔. 권장 순서는 B1 섀도 맵 → A1·A2 → A3이며, A·B는 `src/render/` 안에서 끝나 시뮬레이션·세이브에 영향이 없고 C2는 `TileMap`과 `kVersion` 상향을 동반함
- **지형 비주얼 1차 개선 (`docs/6` 권장 순서대로 B1 → A1 → A2 → A3).** 전부 `src/render/`와 `tools/gen_assets.py` 안에서 끝났고 시뮬레이션·저장 포맷·맵 포맷은 그대로다 — 단위 테스트 63개 전부 통과, AI 대 AI 소크 30판 실패 0건
- **그림자(섀도 맵)**: 해의 눈으로 장면을 한 번 그려 2048² 깊이 맵에 담고, 본 패스에서 그늘이면 색을 `kShadowTint`만큼 어둡게 한다(3x3 PCF + 경사 비례 바이어스). 맵 전체가 아니라 카메라가 보는 범위만 덮고, 빛 절두체 중심을 섀도 맵 텍셀 격자에 맞춰 끊어 화면을 밀 때 그림자 가장자리가 기어다니지 않게 했다. 전장의 안개에 가려 안 보이는 개체는 그림자도 만들지 않는다(그림자로 적 위치가 새면 안 된다). 깊이 패스와 본 패스가 같은 형태를 그리도록 `DrawStructureBody`/`DrawMobileBody`를 뽑아 공유하고, 유닛이 바라보는 각도는 `UpdateUnitFacing`으로 그리기 전에 한 번만 돌린다
- **새 셰이더 `assets/shaders/`**: `scene.vs/fs`(월드 지오메트리 — 그림자·안개), `depth.vs/fs`(깊이 패스). 확산광은 예전처럼 정점 색에 구워 둔 채 두고 셰이더는 그림자와 안개만 곱하거나 섞는다 — 지형 경사 대비와 유닛 면 음영이 이미 맞춰진 값이기 때문. **셰이더 컴파일이 실패하면 모든 모델이 raylib 기본 셰이더로 돌아가 예전과 똑같이 그려진다**(GLSL 330을 못 쓰는 환경에서 화면이 깨지지 않음). 소프트웨어 렌더링(`LIBGL_ALWAYS_SOFTWARE=1`, llvmpipe)에서도 정상 동작 확인
- **지형 AO**: 꼭짓점마다 1~3타일 거리의 이웃을 보고 "주변이 나보다 얼마나 높은가"로 가림 정도를 구해 정점 색에 구워 넣는다(`kAoStrength` 0.40). 메시를 만들 때 한 번만 계산하므로 **런타임 비용 0**. 절벽 수직 면과 벽 옆면은 밑동을 `kAoContact`(0.62)배로 더 어둡게 해 바닥과 닿는 자리가 뜨지 않게 했다
- **하늘과 거리 안개**: 월드를 그리기 전에 화면 전체를 세로 그라디언트(위 하늘색 → 아래 지평선색)로 덮고, 먼 지형을 같은 지평선 색으로 날려 깊이감을 만든다(`kFogMax` 0.42까지만). 안개 거리는 줌에 비례(`distance*1.6+600` ~ `distance*4+3000`)시켜 어느 줌에서나 같은 분위기가 나오게 했다. 전장의 안개 덮개·선택 고리·경로선은 거리 안개와 그림자의 영향을 받지 않는다
- **바닥 타일 텍스처**: 한 칸 40px → **128px**(월드 단위당 1 → 3.2 텍셀), 재질당 변형 3~4종(아틀라스 15칸 → 22칸), 중립에서 살짝 벗어난 색 치우침 추가. 해상도만 올렸더니 무늬가 또렷해져 오히려 타일 격자가 보이는 역효과가 났고, ① 타일보다 큰 저주파 얼룩 제거 ② 변형 수 증가로 해결했다. 아틀라스가 가로 한 줄이라 밉맵은 넣지 않았다(축소 단계에서 이웃 칸이 번진다)
- 성능(Intel HD 620): `--bench 1000`에서 셰이더 켬 51.8fps / 끔 52.1fps로 차이 0.6%(이 구간은 시뮬레이션이 병목). 최대 줌아웃(거리 2300)에서도 프레임 시간이 수직 동기 상한(16.5ms) 안에 들어간다
- **하늘을 켜자 드러난 지형 메시의 틈 수정.** 벽·절벽 둘레에 밝은 회색 띠가 보이던 것은 조명이 아니라 **메시의 틈으로 하늘이 비친 것**이었다(띠의 색이 하늘 그라디언트와 세 채널 모두 정확히 일치). 지형은 속이 빈 표면이라 틈이 나면 배경이 그대로 보이는데, 배경이 거의 검던 때는 접지 그림자처럼 보여 드러나지 않았다. 틈은 ① 제 고도로 평평하게 그리는 절벽 접촉 타일과 꼭짓점 높이를 보간해 그리는 일반 타일이 만나는 모서리 ② 윗면 높이가 서로 다른 이웃 벽 타일 사이의 단차(벽은 고도 0 고정이라 기복 있는 지형에서 자주 생김) 두 곳이었다. 이제 모든 면이 `drawnHeight`(이웃이 실제로 그리는 표면 높이)까지 치마를 둘러 막는다. 검증은 "3D 화면에서 하늘 그라디언트와 같은 색인 픽셀 수"로 했고 20,843 → 0
- 해를 등진 면이 두 번 어두워지던 문제 수정: 확산광은 정점 색에 구워져 있는데 거기에 섀도 맵까지 곱하면 같은 이유로 두 번 어두워져 거의 검게 된다. 이제 해를 마주보는 정도(`smoothstep(0, 0.35, N·L)`)만큼만 그림자를 적용한다
- 에셋 복사를 `POST_BUILD`에서 `ALL` 커스텀 타깃(`rts_assets`)으로 변경. POST_BUILD는 실행 파일을 다시 링크할 때만 돌아서 **셰이더나 그림만 고치면 복사가 안 된 채 예전 에셋으로 실행**된다(셰이더 수정 중 실제로 걸림). 이제 매 빌드마다 복사한다
- **공중전 추가: 전투기와 공항.** 지상전만 있던 전장에 나는 유닛을 넣었다. `UnitKind`에 `Fighter`(전투기)와 `Airfield`(공항)가 생겼고, 공항(`N`, 광물 225 / 35초)에서 전투기(광물 125 / 16초, HP 70, 공격 12 / 0.8초, 사거리 90, 속도 230, 시야 340, 인구 3)를 뽑는다
- 비행 규칙은 능력치가 아니라 종류로 정해진다(`IsFlying`, `core/unit.h`): 경로탐색을 하지 않고 벽·절벽·건물 위를 똑바로 지나가며, 지면이 아니라 지형 위 `FLIGHT_HEIGHT`(110)를 난다. 건물을 지어도 밀려나지 않고(`EjectUnits` 제외), 밀어내기(separation)는 같은 층끼리만 일어난다
- **사거리 판정을 높이를 뺀 지상 평면 거리로 바꿨다**(`GroundDistanceToBody`). 높이를 포함하면 비행 고도(110) 때문에 병사(사거리 60)가 머리 위 전투기를 영영 맞힐 수 없다. 덕분에 따로 대공 무기를 두지 않고도 모든 전투 유닛이 공중과 지상을 함께 친다. 광산 채집·건설처럼 "붙었는가"를 보는 판정은 예전처럼 높이를 포함한 `DistanceToBody` 그대로
- AI도 공군을 쓴다: 병영을 다 지은 뒤 공항을 `ai_airfields`(기본 1)개 짓고 전투기를 생산해, 방어와 공격 병력에 병사와 함께 포함시킨다. `ai_airfields`를 0으로 두면 예전처럼 지상군만 쓴다
- 모델·그림: 전투기는 삼각익 제트(새 `AddWing`으로 삼각판을 만든다 — 상자만으로는 날개가 십자 슬래브처럼 보였다), 공항은 활주 갑판 + 관제탑. 초상 스프라이트도 유닛 3종(시트 16행 → 24행) / 건물 4종(3칸 → 4칸)으로 늘림(`tools/gen_assets.py`). 고른 전투기는 지면까지 가는 가는 선으로 지상 좌표를 보여 준다
- 저장 포맷 `kVersion` 3 → 4 (`UnitKind`에 값이 끼어들어 기존 값이 밀렸다) — 이전 저장/리플레이 파일은 기존과 같이 호환되지 않는다. 새 단축키 `N`(`keys.build_airfield`), 새 밸런스 키 `units.Fighter` / `units.Airfield` / `ai_airfields`
- 단위 테스트 63개 → 69개 (비행 고도 유지, 절벽·벽 통과, 지상 유닛의 대공 사격, 공중/지상 밀어내기 분리, 공항만 전투기 생산, AI가 실제로 공항을 짓고 전투기를 띄우는지)
- 그 AI 테스트가 바로 버그를 하나 잡았다: `BuildError`가 지을 수 있는 건물을 `Barracks`/`Depot`/`Base`로 **하드코딩한 화이트리스트**로 검사하고 있어서, 공항은 플레이어가 배치해도 AI가 명령을 내려도 "지을 수 없는 건물입니다"로 거절됐다. 목록에 `Airfield`를 추가. 유닛 종류를 늘릴 때 같이 고쳐야 하는 자리가 여기 말고도 몇 군데 있다(`TrainError`의 건물↔유닛 짝, `Decide`의 전투 유닛 판정, `ResolveAttacks`의 무장 판정, 렌더러의 표시 이름·스프라이트 행·모델 인덱스)
- `rts_soak`의 불변식도 손봤다: "유닛이 벽 안에 있으면 실패"는 공중 유닛에는 틀린 검사다(벽 위를 지나가는 것이 정상). 나는 유닛은 대신 **지형 위 `FLIGHT_HEIGHT`에 떠 있는지**를 검사한다. 고치기 전 소크 40판 중 18판이 이 검사로 실패했다

# 2026-12-26

- **드론 항공모함 추가.** `UnitKind`에 `Carrier`(드론 항공모함)와 `Drone`이 생겼다. 공항에서 `E`로 모함(광물 400 / 45초, HP 420, 인구 6)을 뽑으면 **드론 5기를 싣고 나오고**, 모함을 고른 뒤 `Q`로 드론(광물 40 / 7초)을 더 생산해 **최대 10기**까지 채운다. 드론이 격추되면 그만큼 다시 뽑아 채운다
- 모함은 **무기가 없다**(공격 0). 적이 출격 거리(`range` 200) 안에 들어오면 격납고의 드론을 한 틱에 한 기씩 내보내고, 싸울 일이 없어져 드론이 모함에 다시 붙으면(`DRONE_DOCK_RANGE` 34) 거둬들인다. 새 패스 `UpdateCarriers`가 이 출격/귀환과 "모함을 잃은 드론 제거"를 한다
- 드론은 모함에 매여 있다: `DRONE_LEASH`(300) 밖으로 나가지 않고, 적이 없으면 모함으로 돌아가며, **따로 선택하거나 명령할 수 없다**(클릭·드래그 선택에서 제외). 모함이 떨어지면 함께 사라진다. 인구는 0이고 모함이 6을 대신 낸다
- 새 필드 `Unit::carrier`(드론 → 소속 모함)와 `Unit::drones`(모함 → 격납 수). 격납 한도는 `DroneTotal`(격납 + 출격 + 대기열)로 검사하므로 생산을 여러 번 눌러도 10기를 넘지 않는다
- `ResolveAttacks`에 "공격력이 0이면 쏘지 않는다"는 줄을 추가했다 — 모함에 공격 명령을 내려도 때리는 시늉조차 하지 않는다(교전은 전부 드론이 한다)
- AI도 모함을 쓴다(`ai_carriers`, 기본 1): 공항이 서면 **보급고와 같은 방식으로 모함 값을 모으는 동안 다른 생산을 멈춘다** — 안 그러면 전투기·병사가 광물을 먼저 다 써서 400을 모으지 못한다(실측: 이 장치가 없으면 30분을 돌려도 모함이 0대, 넣은 뒤에는 3분에 1대 + 드론 10기). 단 인구 여유가 없으면 붙잡지 않고 포기한다(인구가 찬 채로 아무것도 못 뽑는 교착 방지)
- UI: 한 건물이 두 가지를 뽑을 때 쓰는 두 번째 생산 키 `train2`(기본 `E`) 추가. 모함 선택 시 명령 패널에 **드론** 버튼, 정보 패널에 `드론 n / 10 (격납 m) 출격 거리 200` 표시
- 모델: 모함은 **타원형 렌즈 선체**(가로세로 약 2.1:1, 가운데가 부푼 렌즈 단면) 위에 타원 비행 갑판·갑판 격납구 둘·함교·엔진 두 기, 드론은 네 팔 로터의 소형 기체. 초상 스프라이트도 유닛 5종(24행 → 40행)으로 확장
- 곡면을 만들려고 `AddEllipseSlab`(타원 슬래브)과 `AddLitTri`/`AddLitQuad`를 추가했다. 상자(`AddBox`)는 면마다 법선을 미리 줄 수 있지만 곡면은 그럴 수 없어서, 세 점의 외적으로 법선을 구해 `FaceLight`로 음영을 넣는다
- 저장 포맷 `kVersion` 4 → 5 (`Unit`에 `carrier`/`drones` 추가, `UnitKind` 값이 또 밀렸다) — 이전 저장/리플레이 파일은 호환되지 않는다
- **소크가 잡은 버그: 나는 유닛이 맵 밖으로 나갔다.** 공중 유닛은 벽에 막히지 않는데 맵 경계도 벽이 아니라서(`IsWall`은 범위 밖을 false로 본다) 아무것도 막아 주지 않았다. 40판 중 8판에서 모함이 아래쪽 경계를 0.2만큼 넘어 소크 불변식에 걸렸다(재현해 확인: 전부 모함, 틱 5300~5400). 이제 `InsideMap`이 나는 유닛의 위치·목표를 맵 안으로 가두고, 가장자리의 모함이 드론을 내보낼 때 생기는 위치도 같이 가둔다. 지상 유닛은 예전처럼 `PushOutOfWalls`가 막아 준다
- 단위 테스트 69개 → 76개 (탑재 5기로 시작·적이 없으면 출격하지 않음, 출격 후 적이 사라지면 귀환해 재탑재, 모함 격추 시 드론 소멸, 생산으로 10기까지만, 모함은 스스로 쏘지 않음, AI가 모함을 띄우고 드론을 내보냄, 나는 유닛이 맵 밖으로 나가지 않음)
- **대공 사격을 종류로 가르고 해병을 추가했다.** 그동안은 모든 전투 유닛이 공중과 지상을 함께 쳤다 — 소총을 든 병사가 머리 위 전투기를 떨어뜨리는 것이 이상했다. 이제 `CanHitAir`(`core/unit.h`)가 **해병·전투기·드론**만 공중을 칠 수 있게 하고, 병사는 지상만 친다. 공중은 예전처럼 지상을 자유롭게 치므로 대공 없이 지상군만 모으면 일방적으로 맞는다
- **해병**(광물 100 / 13초, HP 70, 공격 9 / 1.1초, 사거리 110, 인구 2): 유일한 대공 지상군. 병영에서 `E`로 뽑는다. 병사보다 비싸고 무르지만 사거리가 길다 — 비행 고도(110)와 상관없이 지상 평면 거리로 재므로 머리 위를 지나는 전투기에 닿는다
- 판정은 `CanAttack(공격자, 대상)` 하나로 모으고 **네 곳에서 모두** 본다: 적 탐색(`FindEnemy`), 교전 유지(`Engage`), 공격 명령(`Decide`), 실제 피해(`ResolveAttacks`). 한 곳이라도 빠지면 "쫓아는 가는데 때리지 못한다"거나 "명령으로는 때려진다" 같은 구멍이 생긴다
- 칠 수 없는 상대에게 공격 명령을 내리면 **명령을 버리고 대기로 돌아간다**(끝없이 쫓아다니지 않는다). 플레이어가 공중을 우클릭했는데 고른 유닛에 대공이 하나도 없으면 "공중을 칠 수 없습니다 (해병·전투기)"라고 알려 준다
- 무장 판정이 `Decide`와 `ResolveAttacks`에 따로 있던 것을 `IsArmed`(`core/unit.h`) 하나로 모았다 — 종류를 늘릴 때 고칠 곳을 줄이기 위해서다
- AI도 병영에서 **병사 둘에 해병 하나** 꼴로 섞어 뽑는다(실측: 5분에 병사 16 / 해병 8). 안 그러면 적 전투기·모함 앞에서 아무것도 하지 못한다
- 선택 패널의 요약을 `일꾼 / 병사 / 전투기 / 건물`에서 `일꾼 / 보병 / 공중 / 건물`로 바꿨다(해병·항공모함이 생겨 예전 분류가 맞지 않는다)
- 모델: 해병은 두꺼운 장갑에 하늘을 겨눈 대공 발사관 두 통(끝은 주황색 탄두) — 위에서 봐도 병사의 긴 소총과 바로 구별된다. 초상 스프라이트도 유닛 6종(40행 → 48행)으로 확장
- 저장 포맷 `kVersion` 5 → 6 (`UnitKind`에 `Marine`이 끼어들어 값이 또 밀렸다) — 이전 저장/리플레이 파일은 호환되지 않는다
- 단위 테스트 76개 → 79개 (병사는 전투기를 못 치고 해병은 친다 / 병사에게 전투기 공격 명령을 내리면 쫓아가지 않고 명령을 버린다 / 해병은 지상도 친다 / 드론·모함도 대공이 있어야 친다)
