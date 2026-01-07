#pragma once

// A small test harness: TEST_CASE registers a function, CHECK records a
// failure and carries on, REQUIRE records a failure and ends the test case.

#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace check {

struct TestCase {
    const char* name;
    void (*run)();
};

// Thrown by REQUIRE to leave a test case that cannot continue.
struct Abort {};

inline std::vector<TestCase>& registry()
{
    static std::vector<TestCase> cases;
    return cases;
}

inline int& failure_count()
{
    static int count = 0;
    return count;
}

struct Registrar {
    Registrar(const char* name, void (*run)()) { registry().push_back({name, run}); }
};

inline void fail(const char* file, int line, const std::string& message)
{
    ++failure_count();
    std::cerr << file << ':' << line << ": " << message << '\n';
}

}  // namespace check

#define CHECK_JOIN_AGAIN(a, b) a##b
#define CHECK_JOIN(a, b) CHECK_JOIN_AGAIN(a, b)

#define TEST_CASE(name)                                                        \
    static void CHECK_JOIN(test_case_, __LINE__)();                            \
    static const check::Registrar CHECK_JOIN(test_registrar_, __LINE__){       \
        name, CHECK_JOIN(test_case_, __LINE__)};                               \
    static void CHECK_JOIN(test_case_, __LINE__)()

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            check::fail(__FILE__, __LINE__, "CHECK(" #condition ") failed");   \
        }                                                                      \
    } while (false)

#define REQUIRE(condition)                                                     \
    do {                                                                       \
        if (!(condition)) {                                                    \
            check::fail(__FILE__, __LINE__, "REQUIRE(" #condition ") failed"); \
            throw check::Abort{};                                              \
        }                                                                      \
    } while (false)

#define CHECK_NEAR(actual, expected, tolerance)                                \
    do {                                                                       \
        const double check_actual = (actual);                                  \
        const double check_expected = (expected);                              \
        if (!(std::abs(check_actual - check_expected) <= (tolerance))) {       \
            std::ostringstream check_message;                                  \
            check_message << std::setprecision(17) << "CHECK_NEAR(" #actual    \
                          << ", " #expected ") failed: got " << check_actual   \
                          << ", expected " << check_expected;                  \
            check::fail(__FILE__, __LINE__, check_message.str());              \
        }                                                                      \
    } while (false)

#define CHECK_THROWS_AS(expression, exception_type)                            \
    do {                                                                       \
        bool check_threw = false;                                              \
        try {                                                                  \
            static_cast<void>(expression);                                     \
        } catch (const exception_type&) {                                      \
            check_threw = true;                                                \
        } catch (...) {                                                        \
        }                                                                      \
        if (!check_threw) {                                                    \
            check::fail(__FILE__, __LINE__,                                    \
                        "expected " #expression " to throw " #exception_type); \
        }                                                                      \
    } while (false)
