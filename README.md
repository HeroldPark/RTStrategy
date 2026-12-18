# Raylib RTS Starter

C++17 + raylib 5.5로 만든 최소 RTS 엔진 스타터입니다.
WSL2 Ubuntu + CMake 환경에서 바로 빌드·실행할 수 있습니다.

- 고정 틱 시뮬레이션(**20Hz**, `FIXED_DT = 1.0f / 20.0f`)과 렌더링(**최대 60fps**)을 accumulator 패턴으로 분리
- 유닛 8기 배치, 클릭 / 드래그 박스 선택, 우클릭 이동 명령(대형 배치 + separation steering)
- `Camera2D`: WASD·방향키 이동, 마우스 휠 줌(커서 아래 좌표 고정)
- 화면 HUD: FPS, 시뮬레이션 Tick 카운트, 선택된 유닛 수, 조작법 안내

## 파일 구조

```text
RTStrategy/
├── CMakeLists.txt      # C++17, FetchContent로 raylib 5.5 내려받기, rts_starter 타깃
├── README.md
└── src/
    └── main.cpp        # 시뮬레이션 루프, 입력, 선택/이동 명령, 렌더링, HUD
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

> HUD 텍스트는 raylib 기본 폰트에 한글 글리프가 없어서 영어로 표시합니다.
> (한글 HUD가 필요하면 TTF 파일을 `LoadFontEx`로 불러 한글 코드포인트를 등록하면 됩니다.)

## 4. 코드 읽기 가이드 (`src/main.cpp`)

1. **상수/설정** — 파일 맨 위에 `FIXED_DT = 1.0f / 20.0f`, 유닛 속도, separation 강도,
   카메라 줌 범위 등 튜닝 값이 모여 있습니다.
2. **`Unit` 구조체** — `id`와 `generation` 필드는 실무 RTS에서 쓰는
   "(인덱스 + 세대) 핸들" 패턴을 엿보기 위한 것입니다. `std::vector`가 재할당되거나
   슬롯이 재사용될 때 인덱스만 들고 있으면 다른 유닛을 가리킬 수 있으므로,
   `UnitHandle { index, generation }`을 저장해 두고 `generation`이 달라지면 무효로
   처리하는 방식입니다. 이 스타터는 단순히 `std::vector<Unit>`을 그대로 순회하되
   필드만 미리 준비해 두었습니다.
3. **accumulator 패턴** — `main()`에서 프레임 시간을 `accumulator`에 쌓고
   `FIXED_DT`(0.05초)만큼 차면 `SimulateTick()`을 한 번 실행합니다.
   렌더링이 60fps든 144fps든 시뮬레이션은 항상 20Hz로 동일하게 돌아갑니다.
   남은 `accumulator / FIXED_DT` 값(alpha)으로 이전 틱과 현재 틱 사이를 보간해
   유닛을 그리기 때문에 20Hz 시뮬레이션도 화면에서는 부드럽게 움직입니다.
4. **좌표 변환** — 마우스 화면 좌표는 모두 `GetScreenToWorld2D(mouse, camera)`로
   월드 좌표로 바꿉니다. 단일 클릭 판정, 드래그 박스의 시작/끝 모서리, 우클릭 이동
   지점, 줌 시 커서 기준 target 보정이 모두 이 함수를 사용하므로 카메라의
   `offset`·`target`·`zoom`이 정확히 반영됩니다.
5. **separation steering** — `SimulateTick()`에서 모든 유닛 쌍을 검사해
   두 반지름 + 여유(`SEPARATION_MARGIN`) 안에 들어오면 겹친 비율에 비례해
   서로 반대 방향으로 밀어냅니다. 이동 명령이 있는 유닛은 목표 방향 속도에 이 힘이
   더해지고, 속도는 `UNIT_MAX_SPEED`로 제한됩니다.
6. **대형(formation) 이동** — 우클릭 시 선택 유닛들이 한 점에 몰리지 않도록
   클릭 지점을 중심으로 격자 슬롯을 나눠 목표를 배분합니다.
   도착한 유닛은 `hasTarget`을 유지하므로 다른 유닛에 밀려나도 제자리 슬롯으로 돌아옵니다.

## 5. 튜닝 포인트 (`src/main.cpp` 상단 상수)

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
- 실행 시 OpenGL/GLX 오류 또는 빈 창 → `LIBGL_ALWAYS_SOFTWARE=1 ./build/rts_starter`
- 첫 빌드가 오래 걸림 → 정상입니다. raylib 소스 전체를 함께 컴파일하는 첫 빌드만 오래 걸립니다.

# 2026-12-18
   - 최초 프로젝트 생성