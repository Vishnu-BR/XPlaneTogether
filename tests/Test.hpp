#pragma once

#include <cmath>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace xpt::test {
using Test = std::pair<std::string, std::function<void()>>;
inline std::vector<Test>& registry() { static std::vector<Test> tests; return tests; }
struct Register { Register(std::string name, std::function<void()> fn) { registry().emplace_back(std::move(name), std::move(fn)); } };
inline void require(bool condition, const char* expression) { if (!condition) throw std::runtime_error(expression); }
}

#define XPT_JOIN_INNER(a,b) a##b
#define XPT_JOIN(a,b) XPT_JOIN_INNER(a,b)
#define TEST_CASE(name) static void XPT_JOIN(test_, __LINE__)(); static ::xpt::test::Register XPT_JOIN(reg_, __LINE__)(name, XPT_JOIN(test_, __LINE__)); static void XPT_JOIN(test_, __LINE__)()
#define REQUIRE(expr) ::xpt::test::require(static_cast<bool>(expr), #expr)
#define REQUIRE_NEAR(a,b,e) ::xpt::test::require(std::fabs((a)-(b)) <= (e), #a " ~= " #b)
