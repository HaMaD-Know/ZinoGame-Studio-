#pragma once
// What an exported desktop game needs: its project sits behind the program in the same file, saves go to the player's own
// folder, problems are shown in a window, and the online service is asked in the background.
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
// laptops with two graphics chips take the fast one
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace zino::standalone {
#ifdef _WIN32
inline constexpr const char* kSystem = "windows";
inline std::wstring wide(const std::string& s) {
  std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
  return w;
}
#else
inline constexpr const char* kSystem = "desktop";
#endif

inline std::string read(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), {}};
}
inline void fail(const std::string& text) {
  std::cerr << text << "\n";
#ifdef _WIN32
  if (!GetConsoleWindow() && !std::getenv("ZINO_QUIET")) MessageBoxW(nullptr, wide(text).c_str(), L"Zino", MB_OK | MB_ICONERROR);
#endif
}

/// The program file ends with the project, "ZINOGAME" and the project's length in 8 bytes. A signature may follow.
inline std::string ownGame() {
#ifdef _WIN32
  std::wstring me(32768, 0);
  me.resize(GetModuleFileNameW(nullptr, me.data(), DWORD(me.size())));
#else
  std::error_code none;
  const std::filesystem::path me = std::filesystem::read_symlink("/proc/self/exe", none);
#endif
  std::ifstream f(std::filesystem::path(me), std::ios::binary | std::ios::ate);
  if (!f) return "";
  const int64_t all = f.tellg(), look = std::min<int64_t>(all, 65536);
  std::string end(size_t(look), 0);
  f.seekg(all - look);
  f.read(end.data(), look);
  const std::string mark = std::string("ZINO") + "GAME";  // in two parts, so the program itself doesn't hold it
  size_t at = end.rfind(mark);
  if (at == std::string::npos || at + 16 > end.size()) return "";
  uint64_t n = 0;
  for (int i = 0; i < 8; i++) n |= uint64_t(uint8_t(end[at + 8 + size_t(i)])) << (8 * i);
  const int64_t from = all - look + int64_t(at) - int64_t(n);
  if (!n || n > uint64_t(all) || from < 0) return "";
  std::string game(n, 0);
  f.seekg(from);
  f.read(game.data(), int64_t(n));
  return f ? game : "";
}

/// Where a game keeps what its scripts save.
inline std::filesystem::path saveFile(const std::string& name) {
  std::string clean;
  for (char c : name) clean += uint8_t(c) < 32 || std::strchr("<>:\"/\\|?*.", c) ? '_' : c;
  std::filesystem::path dir;
#ifdef _WIN32
  if (const wchar_t* d = _wgetenv(L"APPDATA")) dir = d;
  dir /= "Zino Games";
  dir /= std::filesystem::path(wide(clean));
#else
  if (const char* d = std::getenv("XDG_DATA_HOME")) dir = d;
  else if (const char* h = std::getenv("HOME")) dir = std::filesystem::path(h) / ".local/share";
  dir = dir / "zino-games" / clean;
#endif
  std::error_code none;
  std::filesystem::create_directories(dir, none);
  return dir / "save.json";
}
/// Only this player knows it. The service turns it into the player's number.
inline std::string secret() {
  std::random_device r;
  std::string s;
  for (int i = 0; i < 32; i++) s += "0123456789abcdef"[r() % 16];
  return s;
}

/// Asks the online service one thing after another without holding up the game.
class Link {
 public:
  struct Reply { std::string what, text; int status = 0; };
  ~Link() {
    { std::lock_guard l(m_); stop_ = true; }
    wake_.notify_all();
    if (work_.joinable()) work_.join();
  }
  void send(const std::string& url, const std::string& what, const std::string& body) {
    { std::lock_guard l(m_); asks_.push_back({url, what, body}); }
    if (!work_.joinable()) work_ = std::thread([this] { run(); });
    wake_.notify_all();
  }
  bool take(Reply& r) {
    std::lock_guard l(m_);
    if (replies_.empty()) return false;
    r = std::move(replies_.front());
    replies_.pop_front();
    return true;
  }

 private:
  struct Ask { std::string url, what, body; };
  std::mutex m_;
  std::condition_variable wake_;
  std::deque<Ask> asks_;
  std::deque<Reply> replies_;
  std::thread work_;
  bool stop_ = false;

  void run() {
    for (;;) {
      std::unique_lock l(m_);
      wake_.wait(l, [this] { return stop_ || !asks_.empty(); });
      if (asks_.empty()) return;  // what was asked before leaving is still sent
      Ask a = std::move(asks_.front());
      asks_.pop_front();
      l.unlock();
      Reply r{a.what, "", 0};
      r.status = post(a.url, a.body, r.text);
      l.lock();
      replies_.push_back(std::move(r));
    }
  }
#ifdef _WIN32
  static int post(const std::string& url, const std::string& body, std::string& out) {
    struct Handle {
      HINTERNET h;
      ~Handle() { if (h) WinHttpCloseHandle(h); }
    };
    std::wstring u = wide(url);
    URL_COMPONENTS c{};
    c.dwStructSize = sizeof c;
    c.dwHostNameLength = c.dwUrlPathLength = c.dwExtraInfoLength = DWORD(-1);
    if (!WinHttpCrackUrl(u.c_str(), DWORD(u.size()), 0, &c)) return 0;
    Handle s{WinHttpOpen(L"ZinoGame", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!s.h) return 0;
    WinHttpSetTimeouts(s.h, 10000, 10000, 20000, 20000);
    Handle k{WinHttpConnect(s.h, std::wstring(c.lpszHostName, c.dwHostNameLength).c_str(), c.nPort, 0)};
    if (!k.h) return 0;
    std::wstring path = std::wstring(c.lpszUrlPath, c.dwUrlPathLength) + std::wstring(c.lpszExtraInfo, c.dwExtraInfoLength);
    Handle r{WinHttpOpenRequest(k.h, L"POST", path.empty() ? L"/" : path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, c.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)};
    if (!r.h || !WinHttpSendRequest(r.h, L"Content-Type: text/plain\r\n", DWORD(-1), const_cast<char*>(body.data()), DWORD(body.size()), DWORD(body.size()), 0) || !WinHttpReceiveResponse(r.h, nullptr)) return 0;
    DWORD status = 0, size = sizeof status, n = 0;
    WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
    for (char part[16384]; WinHttpReadData(r.h, part, sizeof part, &n) && n && out.size() < 8u << 20;) out.append(part, n);
    return int(status);
  }
#else
  static int post(const std::string&, const std::string&, std::string&) { return 0; }  // only the Windows export is online so far
#endif
};
}  // namespace zino::standalone
