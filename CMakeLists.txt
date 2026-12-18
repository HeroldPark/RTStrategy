cmake_minimum_required(VERSION 3.16)

project(rts_starter LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# C++17
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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
# 실행 타깃: rts_starter
# ---------------------------------------------------------------------------
add_executable(rts_starter
    src/main.cpp
)

target_link_libraries(rts_starter PRIVATE raylib)
