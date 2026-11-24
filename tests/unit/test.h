// Minimal test registry; no third-party framework is used.
#pragma once

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace og::test {

struct Case {
  const char* name;
  std::function<void()> fn;
};

std::vector<Case>& registry();
void fail(const char* file, int line, const std::string& msg);

struct Registrar {
  Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

}  // namespace og::test

#define OG_CAT2(a, b) a##b
#define OG_CAT(a, b) OG_CAT2(a, b)
#define TEST(name)                                                              \
  static void name();                                                           \
  static ::og::test::Registrar OG_CAT(reg_, name)(#name, name);                 \
  static void name()
#define CHECK(cond)                                                             \
  do {                                                                          \
    if (!(cond)) ::og::test::fail(__FILE__, __LINE__, "CHECK(" #cond ")");      \
  } while (0)
#define CHECK_EQ(a, b)                                                          \
  do {                                                                          \
    auto va_ = (a);                                                             \
    auto vb_ = (b);                                                             \
    if (!(va_ == vb_))                                                          \
      ::og::test::fail(__FILE__, __LINE__, "CHECK_EQ(" #a ", " #b ") values: " + \
                                               std::to_string(va_) + " vs " + std::to_string(vb_)); \
  } while (0)
#define CHECK_OK(expr)                                                          \
  do {                                                                          \
    const auto& st_ = (expr);                                                          \
    if (!st_.is_ok()) ::og::test::fail(__FILE__, __LINE__, #expr ": " + st_.status().to_string()); \
  } while (0)
