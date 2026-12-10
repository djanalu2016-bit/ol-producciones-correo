#pragma once
#include <cstdio>
#include <string>
#include <vector>

struct TestCase {
  const char* name;
  void (*fn)();
};

std::vector<TestCase>& testRegistry();
extern int g_failures;
extern int g_checks;

struct TestRegistrar {
  TestRegistrar(const char* name, void (*fn)()) { testRegistry().push_back({name, fn}); }
};

void expectTrue(bool cond, const char* expr, const char* file, int line);
void expectStrEq(const std::string& a, const std::string& b, const char* ea, const char* eb,
                 const char* file, int line);
void expectIntEq(long a, long b, const char* ea, const char* eb, const char* file, int line);

#define TEST(name)                              \
  static void name();                           \
  static TestRegistrar reg_##name(#name, name); \
  static void name()

#define CHECK(cond) expectTrue((cond), #cond, __FILE__, __LINE__)
#define CHECK_STR(a, b) expectStrEq((a), (b), #a, #b, __FILE__, __LINE__)
#define CHECK_INT(a, b) expectIntEq((long)(a), (long)(b), #a, #b, __FILE__, __LINE__)
