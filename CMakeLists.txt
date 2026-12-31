cmake_minimum_required(VERSION 3.16)

project(rts_starter VERSION 1.0.0 LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# C++17
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# VS Code IntelliSense(clangd/cpptools)용 build/compile_commands.json 생성
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# rts_tests는 기본적으로 빌드하지만, 크로스컴파일(mingw-w64 등)일 때는 기본값을 OFF로 한다:
# rts_tests.exe 자체는 크로스컴파일로 빌드되나 RTS_ASSET_DIR이 빌드 머신의 리눅스 절대경로로
# 박혀서 Windows에서 실행하면 에셋을 못 찾는다. -DRTS_BUILD_TESTS=ON을 명시하면 그 값이 우선한다.
if(NOT DEFINED RTS_BUILD_TESTS)
    if(CMAKE_CROSSCOMPILING)
        set(RTS_BUILD_TESTS OFF)
    else()
        set(RTS_BUILD_TESTS ON)
    endif()
endif()
option(RTS_BUILD_TESTS "rts_tests 단위 테스트 빌드" ${RTS_BUILD_TESTS})

# 빌드 타입을 지정하지 않았으면 Release를 기본값으로 사용한다.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# Raylib 5.5 내려받기 (FetchContent)
#   - 첫 configure 때 GitHub에서 raylib 5.5 소스를 받아 함께 빌드한다.
#   - 빌드 디렉터리(build/)는 언제든 지우고 다시 만들 수 있다.
# ---------------------------------------------------------------------------
include(FetchContent)

# raylib 예제/게임은 이 프로젝트에서 빌드하지 않는다.
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)

# CMake 4.x는 3.4 이하의 정책 호환을 제거했는데, raylib 5.5에 번들된 GLFW 3.4가
# `cmake_minimum_required(VERSION 3.4...3.28)`을 사용한다. CMake 4.x에서도 문제없이
# 설정되도록 최소 정책 버전을 지정한다. (CMake 3.x에서는 무시되는 변수)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 4.0)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()

FetchContent_Declare(
    raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG 5.5
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(raylib)

# ---------------------------------------------------------------------------
# 컴파일 경고: 우리 타깃에만 적용 (raylib/GLFW에는 퍼뜨리지 않는다)
# ---------------------------------------------------------------------------
add_library(rts_warnings INTERFACE)
target_compile_options(rts_warnings INTERFACE -Wall -Wextra -Wshadow)

# ---------------------------------------------------------------------------
# rts_core: 창 없이 동작하는 게임 시뮬레이션 (테스트에서 그대로 링크)
#   - raylib는 Vector2/Color 타입 때문에 링크하지만 창/입력 API는 쓰지 않는다
# ---------------------------------------------------------------------------
add_library(rts_core STATIC
    src/core/ai.cpp
    src/core/json.cpp
    src/core/rules.cpp
    src/core/save.cpp
    src/core/visibility.cpp
    src/core/match.cpp
    src/core/pathfinding.cpp
    src/core/simulation.cpp
    src/core/spatial_grid.cpp
    src/core/tilemap.cpp
    src/core/world.cpp
)
target_include_directories(rts_core PUBLIC src)   # #include "core/unit.h" 처럼 src/ 기준 경로로 포함
target_link_libraries(rts_core PUBLIC raylib PRIVATE rts_warnings)

# ---------------------------------------------------------------------------
# 실행 타깃: rts_starter (소스는 GLOB 대신 명시 나열 — 파일 추가 시 여기에 적는다)
# ---------------------------------------------------------------------------
add_executable(rts_starter
    src/main.cpp
    src/input/input.cpp
    src/input/keys.cpp
    src/input/ui.cpp
    src/render/audio.cpp
    src/render/render.cpp
    src/render/strings.cpp
    src/platform/platform.cpp
    src/platform/settings.cpp
)
target_link_libraries(rts_starter PRIVATE rts_core raylib rts_warnings)

# 에셋(폰트, 그림, 소리, 셰이더, 맵, 밸런스 데이터)을 실행 파일 옆 assets/로 복사한다.
# 게임은 GetApplicationDirectory() 기준으로 찾으므로 어느 디렉터리에서 실행해도 된다.
# POST_BUILD가 아니라 ALL 커스텀 타깃인 이유: POST_BUILD는 실행 파일을 다시 링크할 때만 돌아서
# 셰이더나 그림만 고치면 복사가 안 된 채 예전 에셋으로 실행된다 (셰이더 수정 때 바로 걸린다).
add_custom_target(rts_assets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:rts_starter>/assets
    COMMENT "Copying assets/ next to rts_starter"
)
add_dependencies(rts_assets rts_starter)

# ---------------------------------------------------------------------------
# 단위 테스트: ctest --test-dir build --output-on-failure
# ---------------------------------------------------------------------------
if(RTS_BUILD_TESTS)
    enable_testing()
    add_executable(rts_tests tests/test_simulation.cpp tests/test_gameplay.cpp tests/test_data.cpp)
    target_compile_definitions(rts_tests PRIVATE RTS_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")
    target_link_libraries(rts_tests PRIVATE rts_core rts_warnings)
    add_test(NAME rts_tests COMMAND rts_tests)
endif()

# ---------------------------------------------------------------------------
# rts_soak: AI 대 AI 반복 대전 (크래시/결정론/불변식). 예: ./build/rts_soak 300
# ---------------------------------------------------------------------------
add_executable(rts_soak tools/soak.cpp)
target_link_libraries(rts_soak PRIVATE rts_core rts_warnings)
