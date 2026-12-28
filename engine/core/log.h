// Zino Engine - logging. The platform layer installs a sink (console, Studio panel, ...).
#pragma once
#include <cstdarg>
#include <cstdio>
#include <functional>
#include <string>

namespace zino {
enum class LogLevel { Info, Warn, Error };
inline std::function<void(LogLevel, const std::string&)>& logSink() {
  static std::function<void(LogLevel, const std::string&)> s = [](LogLevel l, const std::string& m) {
    fprintf(l == LogLevel::Info ? stdout : stderr, "[zino] %s\n", m.c_str());
  };
  return s;
}
inline std::string format(const char* f, ...) {
  char b[4096];
  va_list a;
  va_start(a, f);
  vsnprintf(b, sizeof b, f, a);
  va_end(a);
  return b;
}
template <class... A> void logInfo(const char* f, A... a) { logSink()(LogLevel::Info, format(f, a...)); }
template <class... A> void logWarn(const char* f, A... a) { logSink()(LogLevel::Warn, format(f, a...)); }
template <class... A> void logError(const char* f, A... a) { logSink()(LogLevel::Error, format(f, a...)); }
}  // namespace zino

const unsigned char* zinoEmbedded(const char* name, size_t* size);
