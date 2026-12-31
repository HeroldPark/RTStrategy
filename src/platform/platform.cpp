// ============================================================================
//  platform.cpp - 창 생성 (드라이버/환경 문제 대응 포함)
//
//  창 설정: 크기 조절 가능 + 4x MSAA(지원 시) + V-Sync(지원 시)
//  일부 GPU 드라이버는 MSAA 프레임버퍼 설정을 거부해
//  "GLX: Failed to create context: GLXBadFBConfig"로 창 생성이 실패한다.
//  raylib는 한 번 켠 MSAA 플래그를 끌 방법이 없으므로(SetConfigFlags는 OR만 함),
//  실패하면 RTS_NO_MSAA=1을 설정하고 자기 자신을 다시 실행해 MSAA 없이 재시도한다.
//
//  주의: raylib 5.5는 glfwCreateWindow 실패 시 NULL 창 핸들로 GetCurrentMonitor()를 호출해
//  InitWindow 내부에서 Segmentation fault가 난다(반환조차 안 함). 그래서 창 생성 구간에만
//  SIGSEGV 핸들러를 걸어 두고, 거기서 재실행(또는 안내 후 종료)한다.
//
//  MobaXterm 등 SSH X11 포워딩(DISPLAY=localhost:10.0, LIBGL_ALWAYS_INDIRECT=1)에서는
//  간접 GLX가 OpenGL 3.3 core 컨텍스트를 못 만들어 MSAA를 꺼도 실패한다 -> 배포 번들의
//  run.sh가 WSLg DISPLAY=:0으로 전환해 해결한다. 여기서는 안내 메시지만 출력한다.
//
//  Windows(mingw-w64 크로스컴파일)에는 sigaction/setenv/unsetenv/execv("/proc/self/exe")가
//  없다(mingw의 <unistd.h>는 write/_exit는 제공하지만 이들은 아니다). signal()/_putenv_s()/
//  GetModuleFileNameA 기반 자기 자신 재실행으로 대체한다.
// ============================================================================
#include "platform/platform.h"

#include "core/config.h"
#include "raylib.h"

#include <csignal>   // signal (POSIX에서는 sigaction)
#include <cstdlib>   // getenv

#if defined(_WIN32)
// NOGDI/NOUSER: windows.h의 Rectangle/CloseWindow/ShowCursor가 raylib.h의 동명 선언과 충돌한다.
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h> // GetModuleFileNameA (자기 자신 재실행 경로)
#include <unistd.h>  // write, _exit, execv (mingw-w64가 제공)
#else
#include <unistd.h>  // execv, write, _exit
#endif

namespace rts
{
namespace
{

char** g_initArgv    = nullptr;
bool   g_initUseMsaa = false;

#if defined(_WIN32)
void SetEnvVar(const char* name, const char* value) { _putenv_s(name, value); } // 빈 값 = 변수 제거
#else
void SetEnvVar(const char* name, const char* value)
{
    if (value[0] != '\0') setenv(name, value, 1);
    else unsetenv(name);
}
#endif

// SIGSEGV 핸들러이자 일반 실패 처리 함수. 시그널 핸들러 안에서도 안전한 함수(write, execv, _exit)만 쓴다.
void OnWindowInitFailure(int /*sig*/)
{
    if (g_initUseMsaa && g_initArgv != nullptr)
    {
        static const char kRetry[] =
            "[rts_starter] Window creation failed with MSAA x4 - restarting without MSAA\n";
        (void)!write(STDERR_FILENO, kRetry, sizeof(kRetry) - 1);
#if defined(_WIN32)
        char self[MAX_PATH];
        GetModuleFileNameA(nullptr, self, MAX_PATH); // Windows에는 /proc/self/exe가 없다
        execv(self, g_initArgv);                     // 환경에 RTS_NO_MSAA=1이 이미 들어 있다
#else
        execv("/proc/self/exe", g_initArgv); // 환경에 RTS_NO_MSAA=1이 이미 들어 있다
#endif
    }

    static const char kFail[] =
        "\n[rts_starter] Failed to create an OpenGL window.\n"
        "  Try software rendering:  ./run.sh --software\n"
        "  (or LIBGL_ALWAYS_SOFTWARE=1 ./rts_starter)\n"
        "  If you are on an SSH X11-forwarded terminal (MobaXterm etc.,\n"
        "  DISPLAY=localhost:10.0 / LIBGL_ALWAYS_INDIRECT=1), indirect GLX cannot\n"
        "  create an OpenGL 3.3 context. On WSL use:  ./run.sh  (switches to DISPLAY=:0)\n";
    (void)!write(STDERR_FILENO, kFail, sizeof(kFail) - 1);
    _exit(1);
}

void InstallInitCrashHandler(bool enable)
{
#if defined(_WIN32)
    // mingw-w64에는 sigaction이 없다. signal()은 SA_NODEFER/SA_RESETHAND를 보장하지 않지만
    // 이 핸들러는 1회성(재실행 또는 종료로 끝)이라 충분하다.
    signal(SIGSEGV, enable ? OnWindowInitFailure : SIG_DFL);
#else
    struct sigaction sa{};
    sa.sa_handler = enable ? OnWindowInitFailure : SIG_DFL;
    sa.sa_flags   = enable ? (SA_NODEFER | SA_RESETHAND) : 0; // 재실행 후 SIGSEGV가 막힌 채 상속되지 않도록
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, nullptr);
#endif
}

} // namespace

void InitGameWindow(char* argv[], int width, int height)
{
    const bool useMsaa = (std::getenv("RTS_NO_MSAA") == nullptr);
    unsigned int windowFlags = FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT;
    if (useMsaa) windowFlags |= FLAG_MSAA_4X_HINT;
    SetConfigFlags(windowFlags);

    g_initArgv    = argv;
    g_initUseMsaa = useMsaa;
    if (useMsaa) SetEnvVar("RTS_NO_MSAA", "1"); // 핸들러에서 재실행할 때 상속될 환경 (핸들러 안에서 setenv는 안전하지 않음)
    InstallInitCrashHandler(true);

    InitWindow(width, height, "Raylib RTS Starter");

    InstallInitCrashHandler(false);
    SetEnvVar("RTS_NO_MSAA", "");

    if (!IsWindowReady()) // 크래시 없이 실패를 반환한 경우
    {
        OnWindowInitFailure(0);
    }

    SetWindowMinSize(800, 480);
    SetTargetFPS(TARGET_FPS); // 렌더링은 최대 60fps
}

} // namespace rts
