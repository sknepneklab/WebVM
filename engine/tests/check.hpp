// A minimal test harness, so the tests build with nothing but a compiler.

#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace check
{
  inline int failures = 0;
  inline std::vector<std::pair<std::string, std::function<void()>>> tests;

  struct Register
  {
    Register(const char* name, std::function<void()> body) { tests.emplace_back(name, std::move(body)); }
  };

  inline void report(bool ok, const char* what, const char* file, int line, const std::string& detail = "")
  {
    if (ok)
      return;
    if (++failures <= 20)
      std::printf("  FAILED %s:%d: %s %s\n", file, line, what, detail.c_str());
  }

  //! Run all tests, or only number i, i + n, i + 2n, ... so that n processes can share the work.
  inline int run(int i = 0, int n = 1)
  {
    for (std::size_t k = i; k < tests.size(); k += n)
    {
      auto& t = tests[k];
      const int before = failures;
      try { t.second(); }
      catch (const std::exception& e) { failures++; std::printf("  EXCEPTION %s\n", e.what()); }
      std::printf("%s  %s\n", failures == before ? "ok    " : "FAILED", t.first.c_str());
    }
    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
  }
}

#define JOIN2(a, b) a##b
#define JOIN(a, b) JOIN2(a, b)
#define TEST(name) \
  static void JOIN(test_, __LINE__)(); \
  static check::Register JOIN(register_, __LINE__)(name, JOIN(test_, __LINE__)); \
  static void JOIN(test_, __LINE__)()
#define CHECK(x) check::report((x), #x, __FILE__, __LINE__)
#define CHECK_CLOSE(a, b, tol) \
  do { const double a_ = (a), b_ = (b); \
    check::report(std::fabs(a_ - b_) <= (tol), #a " ~ " #b, __FILE__, __LINE__, \
                  "(" + std::to_string(a_) + " and " + std::to_string(b_) + ")"); } while (false)
#define CHECK_VALID(sim) \
  do { const std::string e_ = (sim).tissue().check(); check::report(e_.empty(), "mesh is valid", __FILE__, __LINE__, e_); } while (false)
