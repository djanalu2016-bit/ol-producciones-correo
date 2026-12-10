#include "test_framework.h"

#include <cstring>

std::vector<TestCase>& testRegistry() {
  static std::vector<TestCase> r;
  return r;
}

int g_failures = 0;
int g_checks = 0;

void expectTrue(bool cond, const char* expr, const char* file, int line) {
  g_checks++;
  if (!cond) {
    g_failures++;
    printf("FALLO %s:%d  %s\n", file, line, expr);
  }
}

static std::string visible(const std::string& s) {
  std::string out;
  for (unsigned char c : s) {
    if (c == '\r') out += "\\r";
    else if (c == '\n') out += "\\n";
    else if (c < 32 || c > 126) {
      char b[8];
      snprintf(b, sizeof b, "\\x%02X", c);
      out += b;
    } else out.push_back((char)c);
  }
  if (out.size() > 200) out = out.substr(0, 200) + "...";
  return out;
}

void expectStrEq(const std::string& a, const std::string& b, const char* ea, const char* eb,
                 const char* file, int line) {
  g_checks++;
  if (a != b) {
    g_failures++;
    printf("FALLO %s:%d  %s != %s\n   obtenido: %s\n   esperado: %s\n", file, line, ea, eb,
           visible(a).c_str(), visible(b).c_str());
  }
}

void expectIntEq(long a, long b, const char* ea, const char* eb, const char* file, int line) {
  g_checks++;
  if (a != b) {
    g_failures++;
    printf("FALLO %s:%d  %s != %s (%ld vs %ld)\n", file, line, ea, eb, a, b);
  }
}

int main(int argc, char** argv) {
  const char* only = argc > 1 ? argv[1] : nullptr;
  int ran = 0;
  for (const auto& t : testRegistry()) {
    if (only && strstr(t.name, only) == nullptr) continue;
    printf("-- %s\n", t.name);
    fflush(stdout);
    t.fn();
    ran++;
  }
  printf("\n%d pruebas, %d comprobaciones, %d fallos\n", ran, g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
