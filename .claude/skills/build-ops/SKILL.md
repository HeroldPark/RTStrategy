---
name: build-ops
description: "RTStrategy 빌드·실행 환경 워크플로우 — CMake 설정 변경, raylib 버전, 컴파일 경고, 소스 파일/타깃 추가, 테스트 실행(ctest), VS Code 작업·디버깅 설정, 에셋 복사, WSL2/WSLg OpenGL 오류, 빌드/링크 실패 해결에 사용. 'CMake', '빌드', '컴파일', '링크', 'raylib 버전', '파일 분리', 'WSL', 'WSLg', 'OpenGL', 'GLX' 등을 언급하면 사용할 것."
---

# Build-Ops 가이드

## 명령
```bash
cmake -B build && cmake --build build -j && ./build/rts_starter   # 최초 (raylib 다운로드)
cmake --build build -j && ./build/rts_starter                      # 이후
ctest --test-dir build --output-on-failure                         # 단위 테스트
cmake -B build -DCMAKE_BUILD_TYPE=Debug                            # 디버그 빌드
rm -rf build                                                       # 완전 초기화 (raylib 재다운로드 필요)
timeout 3 ./build/rts_starter; echo $?                             # 스모크 테스트: 124 = 정상
LIBGL_ALWAYS_SOFTWARE=1 ./build/rts_starter                        # WSLg GPU 드라이버 문제 우회
bash scripts/package.sh                                            # Linux 배포 번들 (dist/)
```

## 배포 번들 (`scripts/package.sh`)
- `build-release/`에 Release 빌드 + **ctest 통과해야 진행**, + `-static-libstdc++ -static-libgcc`로 빌드, strip 후 `dist/rts_starter-<버전>-linux-x86_64/`에 `rts_starter`, `run.sh`(`--software` 옵션), `README.txt` 조립 → `.tar.gz` + `.sha256` → 번들 파일을 `~/rts/`에 복사(`INSTALL_DIR`로 변경, 빈 값이면 생략, 같은 이름 파일만 덮어씀)
- 버전은 `CMakeLists.txt`의 `project(... VERSION x.y.z)` — 릴리스 시 여기만 올린다
- 조작법이 바뀌면 스크립트 안 README.txt 조작법도 갱신
- 에셋이 생기면 번들 조립 단계에 복사 추가
- glibc는 동적 링크 — 빌드 머신보다 오래된 배포판에서는 실행 불가. 구형 지원이 필요하면 오래된 Ubuntu 컨테이너에서 빌드

## 소스 구조와 타깃
```
src/core/      config.h, math_util.h, unit.h, simulation.*  -> rts_core (창 없음, 테스트가 링크)
src/input/     input.*                                       -> rts_starter
src/render/    render.*                                      -> rts_starter
src/platform/  platform.*                                    -> rts_starter
src/main.cpp                                                 -> rts_starter
(include는 src/ 기준: #include "core/unit.h" — core/는 다른 폴더를 include하지 않는다)
tests/ test_framework.h, test_simulation.cpp -> rts_tests (ctest)
```
- `add_library`/`add_executable`에 새 `.cpp`를 명시 추가 (GLOB 안 씀 — 파일 추가 시 재configure 누락 방지)
- 구조 변경은 동작 변경과 섞지 않는다. 바꾸면 CLAUDE.md 아키텍처 표와 에이전트 정의의 담당 파일을 갱신
- 디버그 빌드: `cmake -B build-debug -DCMAKE_BUILD_TYPE=Debug && cmake --build build-debug -j` (VS Code F5가 사용)

## 경고 옵션
`rts_warnings` INTERFACE 라이브러리(`-Wall -Wextra -Wshadow`)를 새 타깃에 PRIVATE로 링크한다. 우리 타깃에만 적용. 새 경고가 생기면 고치고 넘어간다.

## 에셋
- 실행 시 작업 디렉터리에 의존하지 않도록: `assets/`를 POST_BUILD로 `$<TARGET_FILE_DIR:rts_starter>/assets`에 복사하고, 코드에서는 `GetApplicationDirectory()` 기준 경로로 로드

## 환경 문제
| 증상 | 조치 |
|------|------|
| `RandR/Xinerama/X Shape headers not found` | README의 apt 패키지 설치 안내 (직접 sudo 실행하지 않음) |
| `Unable to locate package libgl1-dev` | `libgl-dev` 사용 |
| GLX/context 오류, 빈 창 | `LIBGL_ALWAYS_SOFTWARE=1` — 되면 드라이버 문제 |
| CMake 4.x에서 GLFW configure 실패 | `CMAKE_POLICY_VERSION_MINIMUM 3.5` 블록 유지 확인 |
