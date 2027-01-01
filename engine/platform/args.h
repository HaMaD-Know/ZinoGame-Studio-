// Command line and file helpers for the desktop programs.
#pragma once
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct Args {
  std::vector<std::string> v;
  std::string file;
  Args(int n, char** a) : v(a + 1, a + n) {
    for (size_t i = 0; i < v.size(); i++) {
      if (v[i].rfind("--", 0) != 0) { file = v[i]; continue; }
      bool flag = false;
      for (const char* f : {"--header", "--api", "--native", "--edit", "--ground", "--emit-header", "--no-hud", "--no-window"}) flag |= v[i] == f;
      if (!flag) i++;  // skip the option's value
    }
  }
  bool has(const std::string& k) const { for (auto& s : v) if (s == k) return true; return false; }
  std::string get(const std::string& k, const std::string& d) const { for (size_t i = 0; i + 1 < v.size(); i++) if (v[i] == k) return v[i + 1]; return d; }
};
inline std::string readFile(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
