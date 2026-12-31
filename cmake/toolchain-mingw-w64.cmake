# ============================================================================
# toolchain-mingw-w64.cmake
#   WSL2/Linux에서 mingw-w64로 Windows용 rts_starter.exe를 크로스컴파일한다.
#   설치: sudo apt-get install g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix
#   사용: cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw-w64.cmake
#         cmake --build build-win -j
#   결과물(build-win/rts_starter.exe 등)은 Windows에 복사해 실행한다. 생성된 .exe는
#   Wine으로도 실행 확인 가능: wine build-win/rts_starter.exe
# ============================================================================
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)

set(CMAKE_FIND_ROOT_PATH /usr/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# mingw 런타임(libgcc/libstdc++)을 정적 링크: 대상 Windows에 DLL을 따로 깔 필요가 없게 한다.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static -static-libgcc -static-libstdc++")
