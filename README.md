# Raylib RTS Starter

C++17 + raylib 5.5로 만든 최소 RTS 엔진 스타터입니다.
WSL2 Ubuntu + CMake 환경에서 바로 빌드·실행할 수 있습니다.

- 고정 틱 시뮬레이션(**20Hz**, `FIXED_DT = 1.0f / 20.0f`)과 렌더링(**최대 60fps**)을 accumulator 패턴으로 분리
- 유닛 8기 배치, 클릭 / 드래그 박스 선택, 우클릭 이동 명령(대형 배치 + separation steering)
- `Camera2D`: WASD·방향키 이동, 마우스 휠 줌(커서 아래 좌표 고정)
- 화면 HUD: FPS, 시뮬레이션 Tick 카운트, 선택된 유닛 수, 조작법 안내

**개발 환경**

- 역할별 모듈 구조(`src/`): 시뮬레이션은 창 없이 동작하는 `rts_core` 라이브러리로 분리
- 단위 테스트 14개(`ctest`), 배포 스크립트는 테스트 실패 시 중단
- 컴파일 경고 `-Wall -Wextra -Wshadow`를 우리 코드에만 적용 (현재 경고 0, raylib 내부 경고는 제외)
- VS Code: `Ctrl+Shift+B` 빌드, `F5` gdb 디버깅, `compile_commands.json` 기반 IntelliSense
- 배포: `bash scripts/package.sh` → `dist/*.tar.gz` + `~/rts/` 복사 (MobaXterm 환경도 `run.sh`가 처리)
- Claude Code 하네스(`CLAUDE.md`, `.claude/`): 시뮬레이션·입력/카메라·렌더링·빌드·문서 전문 에이전트

**개발 로드맵:** [`docs/1. 개발 로드맵.md`](<docs/1.%20개발%20로드맵.md>) — 명령 시스템 → 맵·경로탐색 → 전투 → 경제·생산 → AI 상대 → 저장·리플레이 → 연출 → 1.0

**소스 코드 구조:** [`docs/2. 소스 코드 구조-v0.1.0.md`](<docs/2.%20소스%20코드%20구조-v0.1.0.md>) — 모듈·빌드 타깃, 고정 틱 루프, 렌더 보간, 시뮬레이션/입력/렌더링/창 생성, 테스트

**단위 테스트 구조:** [`docs/3. 단위 테스트 구조.md`](<docs/3.%20단위%20테스트%20구조.md>) — CMake/CTest 연결, `rts_tests` 이름 필터, `TEST`/`CHECK` 프레임워크 동작, 결정론 테스트

**CMake 빌드 구조:** [`docs/4. CMake 빌드 구조.md`](<docs/4.%20CMake%20빌드%20구조.md>) — configure/build 2단계, 타깃과 PUBLIC/PRIVATE 전파, `CMakeLists.txt` 단계별 해설, 타깃 의존 관계, `build/` 산출물

## 파일 구조

```text
RTStrategy/
├── CMakeLists.txt      # C++17, FetchContent로 raylib 5.5 내려받기, rts_starter 타깃 (버전 지정)
├── README.md
├── assets/
│   └── fonts/          # HUD 폰트 NotoSans-Regular.ttf + OFL.txt(라이선스) — 빌드 시 실행 파일 옆으로 복사
├── CLAUDE.md           # Claude Code용 프로젝트 안내 + 개발 하네스 설명
├── .claude/            # Claude Code 하네스 (전문 에이전트/스킬)
├── docs/               # 번호 매긴 설계 문서 (1. 개발 로드맵, 2. 소스 코드 구조, 3. 단위 테스트 구조, 4. CMake 빌드 구조)
├── .clangd             # clangd 설정 (Cursor/VS Code 정의로 이동·자동완성)
├── .vscode/            # VS Code/Cursor 빌드/테스트 작업, F5 디버깅(gdb), 언어 서버 설정
├── scripts/
│   └── package.sh      # 테스트 → Linux 배포 번들 생성 → ~/rts로 복사
├── src/                # include는 src/ 기준 경로: #include "core/unit.h"
│   ├── core/           # ── rts_core 라이브러리 (창/입력/시간 API 사용 금지 → 테스트에서 창 없이 실행)
│   │   ├── config.h        # 튜닝 상수 (FIXED_DT, 유닛/카메라/입력 값)
│   │   ├── math_util.h     # Vec2Sub, LengthSq, LerpVec2, ClampF, MakeRectFromPoints
│   │   ├── unit.h          # Unit 구조체, RenderPositionOf (렌더 보간)
│   │   └── simulation.*    # CreateInitialUnits, SimulateTick, IssueMoveCommand
│   ├── input/
│   │   └── input.*         # 카메라 이동/줌, 클릭·드래그 선택, 우클릭 이동 명령
│   ├── render/
│   │   └── render.*        # 격자, 유닛, 마커, 선택 박스, HUD
│   ├── platform/
│   │   └── platform.*      # 창 생성 (MSAA 미지원 재시도, 실패 안내)
│   └── main.cpp        # 메인 루프 (accumulator 패턴), 호출 순서만
└── tests/
    ├── test_framework.h   # 외부 의존성 없는 최소 TEST/CHECK 매크로
    └── test_simulation.cpp # 시뮬레이션 단위 테스트 (이동, separation, 대형, 결정론)
```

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
| `Move_ReachesTargetAndStops`              | 목표 도착 후 정지, 도착 후에도 `hasTarget` 유지                  |
| `Move_SpeedPerTickIsUnitSpeed`            | 한 틱 이동량 = `UNIT_SPEED * FIXED_DT`                           |
| `Move_DoesNotOvershootTarget`             | 한 틱 이동량보다 가까운 목표에 정확히 멈춤                         |
| `Tick_SavesPreviousPositionBeforeMoving`  | 매 틱 `previousPosition` 갱신 (렌더 보간 계약), 2틱 이상 확인    |
| `Separation_PushesOverlappingUnitsApart`  | 겹친 두 유닛이 대칭으로 밀려나고 거리가 줄지 않음                  |
| `Separation_HandlesIdenticalPositions`    | 완전히 같은 좌표에서도 NaN 없이 분리                               |
| `Speed_IsClampedToUnitMaxSpeed`           | separation이 더해져도 틱당 이동량 ≤ `UNIT_MAX_SPEED * FIXED_DT` |
| `MoveCommand_NoSelectionDoesNothing`      | 선택이 없으면 `false`, 목표 변경 없음                            |
| `MoveCommand_OnlySelectedUnitsGetTargets` | 선택된 유닛만 목표를 받음                                          |
| `MoveCommand_FormationCenteredAndSpaced`  | 대형 중심 = 클릭 지점, 슬롯 간격 ≥ `FORMATION_SPACING`          |
| `MoveCommand_GroupArrivesWithoutOverlap`  | 8기 그룹 이동 10초 후 모두 슬롯 도착, 겹침 없음                    |
| `Determinism_SameInputsSameResult`        | 같은 명령 → 비트 단위로 같은 위치                                 |

- 테스트가 실제로 버그를 잡는지 시뮬레이션 코드를 일부러 망가뜨려 확인했습니다
  (`previousPosition` 저장 제거, 오버슈트 보정 제거, separation 한쪽만 적용, 속도 제한 약화 → 모두 실패로 검출).
  새 테스트를 쓸 때도 의심되면 같은 방법으로 확인하세요. 예: 이전 틱 값 검사는 첫 틱만 보면 초기값과 같아 저장 누락을 못 잡으므로 2틱 이상 돌립니다.
- 테스트는 `tests/test_simulation.cpp`에 `TEST(이름) { CHECK(...); CHECK_NEAR(a, b, eps); }` 형식으로 추가합니다.
- 결정론 테스트(`Determinism_SameInputsSameResult`)는 같은 명령을 두 번 돌려 위치가 비트 단위로 같은지 확인합니다.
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

## 3. 조작법

| 입력                             | 동작                                                                |
| -------------------------------- | ------------------------------------------------------------------- |
| 마우스 왼쪽 클릭                 | 유닛 하나 선택 (빈 땅 클릭 시 선택 해제)                            |
| 마우스 왼쪽 드래그               | 사각형 박스에 걸친 유닛 모두 선택                                   |
| Shift + 클릭 / Shift + 드래그    | 기존 선택에 추가 (클릭은 토글)                                      |
| 마우스 오른쪽 클릭               | 선택한 유닛들을 클릭 지점으로 이동 (대형 배치, 도착 지점 마커 표시) |
| `W` `A` `S` `D` / 방향키 | 카메라 이동                                                         |
| 마우스 휠                        | 커서 위치를 중심으로 줌 인 / 줌 아웃                                |
| `Esc`                          | 종료                                                                |

> HUD는 `assets/fonts/NotoSans-Regular.ttf`(SIL OFL 1.1)를 `LoadFontEx`로 32px 아틀라스에 굽고 bilinear 필터로 축소해 그립니다.
> 폰트는 실행 파일 위치(`GetApplicationDirectory()`) 기준 `assets/fonts/`에서 찾고, 없으면 raylib 기본 비트맵 폰트로 대체합니다.
> ASCII 글리프만 굽기 때문에 HUD 텍스트는 영어로 표시합니다. (한글 HUD가 필요하면 한글 TTF를 쓰고 `LoadFontEx`에 한글 코드포인트를 넘기면 됩니다.)

## 4. 코드 읽기 가이드 (`src/`)

1. **상수/설정** (`core/config.h`) — `FIXED_DT = 1.0f / 20.0f`, 유닛 속도, separation 강도,
   카메라 줌 범위 등 튜닝 값이 모여 있습니다.
2. **`Unit` 구조체** (`core/unit.h`) — `id`와 `generation` 필드는 실무 RTS에서 쓰는
   "(인덱스 + 세대) 핸들" 패턴을 엿보기 위한 것입니다. `std::vector`가 재할당되거나
   슬롯이 재사용될 때 인덱스만 들고 있으면 다른 유닛을 가리킬 수 있으므로,
   `UnitHandle { index, generation }`을 저장해 두고 `generation`이 달라지면 무효로
   처리하는 방식입니다. 이 스타터는 단순히 `std::vector<Unit>`을 그대로 순회하되
   필드만 미리 준비해 두었습니다.
3. **accumulator 패턴** (`main.cpp`) — `main()`에서 프레임 시간을 `accumulator`에 쌓고
   `FIXED_DT`(0.05초)만큼 차면 `SimulateTick()`을 한 번 실행합니다.
   렌더링이 60fps든 144fps든 시뮬레이션은 항상 20Hz로 동일하게 돌아갑니다.
   남은 `accumulator / FIXED_DT` 값(alpha)으로 이전 틱과 현재 틱 사이를 보간해
   유닛을 그리기 때문에 20Hz 시뮬레이션도 화면에서는 부드럽게 움직입니다.
4. **좌표 변환** (`input/input.cpp`) — 마우스 화면 좌표는 모두 `GetScreenToWorld2D(mouse, camera)`로
   월드 좌표로 바꿉니다. 단일 클릭 판정, 드래그 박스의 시작/끝 모서리, 우클릭 이동
   지점, 줌 시 커서 기준 target 보정이 모두 이 함수를 사용하므로 카메라의
   `offset`·`target`·`zoom`이 정확히 반영됩니다.
5. **separation steering** (`core/simulation.cpp`) — `SimulateTick()`에서 모든 유닛 쌍을 검사해
   두 반지름 + 여유(`SEPARATION_MARGIN`) 안에 들어오면 겹친 비율에 비례해
   서로 반대 방향으로 밀어냅니다. 이동 명령이 있는 유닛은 목표 방향 속도에 이 힘이
   더해지고, 속도는 `UNIT_MAX_SPEED`로 제한됩니다.
6. **대형(formation) 이동** (`core/simulation.cpp`의 `IssueMoveCommand`) — 우클릭 시 선택 유닛들이 한 점에 몰리지 않도록
   클릭 지점을 중심으로 격자 슬롯을 나눠 목표를 배분합니다.
   도착한 유닛은 `hasTarget`을 유지하므로 다른 유닛에 밀려나도 제자리 슬롯으로 돌아옵니다.
   도착 지점 마커는 화면 표시용이라 `input/input.cpp`가 명령이 실제로 내려졌을 때만 설정합니다.
7. **창 생성** (`platform/platform.cpp`) — MSAA 미지원 드라이버면 MSAA 없이 자동 재실행, 그래도 실패하면 안내 후 종료합니다.

## 5. 튜닝 포인트 (`src/core/config.h`)

| 상수                                      | 기본값                  | 의미                             |
| ----------------------------------------- | ----------------------- | -------------------------------- |
| `FIXED_DT`                              | `1.0f / 20.0f`        | 시뮬레이션 틱 간격 (20Hz)        |
| `UNIT_SPEED`                            | `160.0f`              | 유닛 이동 속도 (월드 단위/초)    |
| `SEPARATION_SPEED`                      | `120.0f`              | 겹쳤을 때 밀어내는 최대 속도     |
| `SEPARATION_MARGIN`                     | `4.0f`                | 유닛 사이 최소 여유              |
| `FORMATION_SPACING`                     | `UNIT_RADIUS * 2 + 8` | 이동 대형 간격                   |
| `CAMERA_PAN_SPEED`                      | `520.0f`              | 카메라 이동 속도 (zoom 1.0 기준) |
| `CAMERA_MIN_ZOOM` / `CAMERA_MAX_ZOOM` | `0.35f` / `3.0f`    | 줌 범위                          |
| `MOVE_MARKER_LIFETIME`                  | `1.5f`                | 도착 지점 마커 표시 시간(초)     |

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
├── rts_starter-0.1.0-linux-x86_64.tar.gz         # 배포 파일
├── rts_starter-0.1.0-linux-x86_64.tar.gz.sha256  # 체크섬
└── rts_starter-0.1.0-linux-x86_64/               # 압축 전 폴더 (내용 동일)
    ├── rts_starter     # 실행 파일 (Release, strip)
    ├── assets/fonts/   # HUD 폰트 + OFL 라이선스 (실행 파일 옆에 있어야 함)
    ├── run.sh          # 실행 스크립트 (--software = LIBGL_ALWAYS_SOFTWARE=1, WSLg :0 자동 전환 / --keep-display)
    └── README.txt      # 버전·빌드 해시·필요 패키지·조작법 안내
```

- 만든 뒤 번들 파일(`rts_starter`, `assets/`, `run.sh`, `README.txt`)을 **`~/rts/`로 복사**합니다. 바로 `~/rts/run.sh`로 실행할 수 있습니다.
  - 같은 이름의 파일만 덮어쓰고, `~/rts/`에 있는 다른 파일은 지우지 않습니다.
  - 다른 위치로 복사: `INSTALL_DIR=/원하는/경로 bash scripts/package.sh`
  - 복사 없이 `dist/`만 만들기: `INSTALL_DIR= bash scripts/package.sh`
- 개발용 `build/`와 별도로 `build-release/`에 Release 빌드를 만듭니다. 개발 빌드에는 영향이 없습니다.
- raylib는 정적 링크, `libstdc++`/`libgcc`도 `-static-libstdc++ -static-libgcc`로 실행 파일에 포함합니다.
- **버전**은 `CMakeLists.txt`의 `project(rts_starter VERSION 0.1.0 ...)` 값을 씁니다. 새 버전을 배포할 때는 이 숫자만 올리면 파일 이름에 반영됩니다.
  `README.txt`의 빌드 해시는 마지막 git 커밋 기준이므로, 배포 전에 커밋해 두는 것이 좋습니다.
- `build-release/`, `dist/`는 `.gitignore`에 들어 있어 커밋되지 않습니다.

### 받는 PC에서 실행

```bash
tar xzf rts_starter-0.1.0-linux-x86_64.tar.gz
cd rts_starter-0.1.0-linux-x86_64
./run.sh                # 창이 안 뜨거나 OpenGL/GLX 오류가 나면: ./run.sh --software
```

필요 조건:

- **glibc 2.38 이상** (빌드한 환경 기준 — Ubuntu 24.04 이상). glibc는 동적 링크라 빌드 머신보다 오래된 배포판에서는 실행되지 않습니다.
  구형 배포판을 지원하려면 오래된 Ubuntu 컨테이너 안에서 `scripts/package.sh`를 실행해 빌드해야 합니다.
- OpenGL/X11 런타임 라이브러리 (GLFW가 실행 시 동적으로 불러옵니다):

  ```bash
  sudo apt install -y libgl1 libx11-6 libxrandr2 libxinerama1 libxcursor1 libxi6
  ```
- WSL2라면 WSLg (Windows 11 또는 Windows 10 21H2 이상)

## 8. 데이터 저장 (DB) 방침

**현재는 DB를 사용하지 않습니다.** RTStrategy는 한 PC에서 실행하는 게임이고, 게임 상태는 실행 중 메모리(`std::vector<Unit>`)에만 있습니다. 게임을 끈 뒤 남겨야 할 데이터가 아직 없으므로, DB를 넣으면 설치·연결 설정·배포 요구사항만 늘어납니다.
(AeroLink처럼 데이터를 계속 쌓고 여러 사용자가 웹에서 조회하는 서버 시스템과는 다릅니다.)

### 저장이 필요해질 때 권장 방법

| 필요해지는 기능                         | 권장 방법                                                                                                                                                                                              |
| --------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| 유닛·건물 능력치 같은 게임 데이터 정의 | JSON 같은 데이터 파일 (`assets/data/units.json` 등)                                                                                                                                                  |
| 게임 저장 / 불러오기                    | 저장 파일 하나 (JSON 또는 바이너리)                                                                                                                                                                    |
| 사용자 설정 (해상도, 키 설정, 음량)     | 설정 파일 (`~/.config/rts/settings.json` 등)                                                                                                                                                         |
| 리플레이                                | 플레이어가 내린 **명령만** 기록한 파일. 시뮬레이션은 같은 입력이면 항상 같은 결과가 나오므로(`Determinism_SameInputsSameResult` 테스트로 확인 중) 명령만 다시 돌리면 게임이 그대로 재현됩니다. |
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
