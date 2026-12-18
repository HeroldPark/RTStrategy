// ============================================================================
//  test_framework.h - 외부 의존성 없는 최소 테스트 프레임워크
//
//  사용법:
//    TEST(이름) { CHECK(조건); CHECK_NEAR(a, b, eps); }
//    -> 실행 파일 인자로 이름의 일부를 주면 그 테스트만 실행 (예: ./rts_tests Determinism)
// ============================================================================
#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace rts_test
{

struct TestCase
{
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& Registry()
{
    static std::vector<TestCase> tests;
    return tests;
}

inline int& FailCount()
{
    static int failures = 0;
    return failures;
}

struct Registrar
{
    Registrar(const char* name, void (*fn)()) { Registry().push_back({ name, fn }); }
};

inline void ReportFailure(const char* file, int line, const char* expr)
{
    std::printf("    FAILED %s:%d: %s\n", file, line, expr);
    ++FailCount();
}

inline int RunAll(int argc, char** argv)
{
    const char* filter = (argc > 1) ? argv[1] : nullptr;
    int ran = 0, failedTests = 0;

    for (const TestCase& t : Registry())
    {
        if (filter && std::strstr(t.name, filter) == nullptr) continue;

        const int before = FailCount();
        t.fn();
        ++ran;

        const bool ok = (FailCount() == before);
        if (!ok) ++failedTests;
        std::printf("[%s] %s\n", ok ? " OK " : "FAIL", t.name);
    }

    std::printf("\n%d test(s), %d failed\n", ran, failedTests);
    if (ran == 0)
    {
        std::printf("no tests matched filter '%s'\n", filter ? filter : "");
        return 1;
    }
    return failedTests == 0 ? 0 : 1;
}

} // namespace rts_test

#define TEST(name)                                                        \
    static void name();                                                   \
    static ::rts_test::Registrar name##_registrar(#name, &name);          \
    static void name()

#define CHECK(expr)                                                       \
    do {                                                                  \
        if (!(expr)) ::rts_test::ReportFailure(__FILE__, __LINE__, #expr); \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                             \
    do {                                                                  \
        const double check_near_a_ = static_cast<double>(a);              \
        const double check_near_b_ = static_cast<double>(b);              \
        if (std::fabs(check_near_a_ - check_near_b_) > (eps)) {           \
            std::printf("    %s = %g, %s = %g\n", #a, check_near_a_, #b, check_near_b_); \
            ::rts_test::ReportFailure(__FILE__, __LINE__, "CHECK_NEAR(" #a ", " #b ", " #eps ")"); \
        }                                                                 \
    } while (0)
