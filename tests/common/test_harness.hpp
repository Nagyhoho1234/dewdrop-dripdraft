#pragma once

#include <cmath>
#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace irrigation::test {

struct Failure : std::exception {
    std::string message;
    explicit Failure(std::string msg) : message(std::move(msg)) {}
    const char* what() const noexcept override { return message.c_str(); }
};

struct TestCase {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> cases;
    return cases;
}

inline int& currentTestFailures() {
    static int failures = 0;
    return failures;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) {
        registry().push_back({name, std::move(fn)});
    }
};

inline void recordFailure(const char* file, int line, const std::string& msg) {
    ++currentTestFailures();
    std::cerr << "  [FAIL] " << file << ":" << line << ": " << msg << "\n";
}

inline int runAllTests() {
    int passed = 0;
    int failed = 0;
    const auto& tests = registry();
    std::cout << "Running " << tests.size() << " test(s)...\n";
    for (const auto& tc : tests) {
        currentTestFailures() = 0;
        try {
            tc.fn();
        } catch (const Failure& f) {
            ++currentTestFailures();
            std::cerr << "  [FATAL] " << f.what() << "\n";
        } catch (const std::exception& ex) {
            ++currentTestFailures();
            std::cerr << "  [EXCEPTION] " << ex.what() << "\n";
        } catch (...) {
            ++currentTestFailures();
            std::cerr << "  [EXCEPTION] Unknown exception\n";
        }
        if (currentTestFailures() == 0) {
            std::cout << "  [PASS] " << tc.name << "\n";
            ++passed;
        } else {
            std::cout << "  [FAIL] " << tc.name << " (" << currentTestFailures()
                      << " failure(s))\n";
            ++failed;
        }
    }
    std::cout << "Summary: " << passed << " passed, " << failed << " failed.\n";
    return failed == 0 ? 0 : 1;
}

}  // namespace irrigation::test

#define IRR_TEST_CAT_IMPL(a, b) a##b
#define IRR_TEST_CAT(a, b) IRR_TEST_CAT_IMPL(a, b)

#define TEST_CASE(name)                                                              \
    static void IRR_TEST_CAT(test_fn_, __LINE__)();                                  \
    static ::irrigation::test::Registrar IRR_TEST_CAT(test_reg_, __LINE__)(          \
        name, &IRR_TEST_CAT(test_fn_, __LINE__));                                    \
    static void IRR_TEST_CAT(test_fn_, __LINE__)()

#define CHECK(expr)                                                                  \
    do {                                                                             \
        if (!(expr)) {                                                               \
            ::irrigation::test::recordFailure(__FILE__, __LINE__,                    \
                                              std::string("CHECK failed: ") + #expr);\
        }                                                                            \
    } while (false)

#define REQUIRE(expr)                                                                \
    do {                                                                             \
        if (!(expr)) {                                                               \
            std::ostringstream _oss;                                                 \
            _oss << __FILE__ << ":" << __LINE__ << ": REQUIRE failed: " << #expr;    \
            throw ::irrigation::test::Failure(_oss.str());                           \
        }                                                                            \
    } while (false)

#define CHECK_EQ(lhs, rhs)                                                           \
    do {                                                                             \
        if (!((lhs) == (rhs))) {                                                     \
            std::ostringstream _oss;                                                 \
            _oss << "CHECK_EQ failed: " << #lhs << " == " << #rhs;                   \
            ::irrigation::test::recordFailure(__FILE__, __LINE__, _oss.str());       \
        }                                                                            \
    } while (false)

#define CHECK_NEAR(actual, expected, tol)                                            \
    do {                                                                             \
        const double _a = static_cast<double>(actual);                               \
        const double _e = static_cast<double>(expected);                             \
        const double _t = static_cast<double>(tol);                                  \
        if (!(std::fabs(_a - _e) <= _t)) {                                           \
            std::ostringstream _oss;                                                 \
            _oss << "CHECK_NEAR failed: |" << _a << " - " << _e << "| = "            \
                 << std::fabs(_a - _e) << " > " << _t;                               \
            ::irrigation::test::recordFailure(__FILE__, __LINE__, _oss.str());       \
        }                                                                            \
    } while (false)
