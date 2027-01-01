#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using Length = int;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#include <csignal>
using SOCKET = int;
using Length = size_t;
constexpr int INVALID_SOCKET = -1, SD_SEND = SHUT_WR;
static int closesocket(int s) { return close(s); }
#endif
#include "studio/server.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <random>
#include <thread>

namespace zino::studio {

std::string randomHex(int bytes) {
  std::random_device r;  // the system's own source on every platform we build for
  std::string s;
  for (int i = 0; i < bytes; i++) { unsigned b = r() & 255; s += "0123456789abcdef"[b >> 4]; s += "0123456789abcdef"[b & 15]; }
  return s;
}
static std::string decoded(std::string_view s) {
  std::string o;
  auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; };
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) { o += char(hex(s[i + 1]) * 16 + hex(s[i + 2])); i += 2; }
    else o += s[i] == '+' ? ' ' : s[i];
  }
  return o;
}
static bool sendAll(SOCKET s, const char* p, size_t n) {
  while (n) {
    auto k = send(s, p, Length(std::min<size_t>(n, 4 << 20)), 0);
    if (k <= 0) return false;
    p += k;
    n -= size_t(k);
  }
  return true;
}

std::string Server::start() {
#ifdef _WIN32
  WSADATA w;
  WSAStartup(MAKEWORD(2, 2), &w);
#else
  signal(SIGPIPE, SIG_IGN);
#endif
  SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  int port = 0;
  for (int p : {47810, 47811, 47812, 47813, 47814, 47815, 0}) {  // the page's own storage belongs to one port, so try to keep it
#ifdef _WIN32
    int on = 1;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<char*>(&on), sizeof on);
#else
    int on = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
#endif
    a.sin_port = htons(uint16_t(p));
    if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 && listen(s, 64) == 0) {
      socklen_t n = sizeof a;
      getsockname(s, reinterpret_cast<sockaddr*>(&a), &n);
      port = ntohs(a.sin_port);
      break;
    }
  }
  if (!port) return "";
  secret_ = "/" + randomHex(16) + "/";
  host_ = "127.0.0.1:" + std::to_string(port);
  std::thread([this, s] {
    for (;;) {
      SOCKET c = accept(s, nullptr, nullptr);
      if (c == INVALID_SOCKET) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); continue; }
      int on = 1;
      setsockopt(c, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<char*>(&on), sizeof on);
      std::thread([this, c] { client(intptr_t(c)); }).detach();
    }
  }).detach();
  return "http://" + host_ + secret_;
}

void Server::client(intptr_t socket) {
  static std::atomic<int> open{0};
  const SOCKET s = SOCKET(socket);
  std::string in;
  char part[65536];
  auto more = [&] { auto n = recv(s, part, sizeof part, 0); if (n <= 0) return false; in.append(part, size_t(n)); return true; };
  for (;;) {
    size_t end;
    while ((end = in.find("\r\n\r\n")) == std::string::npos) if (in.size() > 65536 || !more()) { closesocket(s); return; }
    Request q;
    std::string target, host, origin;
    size_t length = 0, at = in.find("\r\n");
    {
      std::string_view line = std::string_view(in).substr(0, at);
      size_t a = line.find(' '), b = line.rfind(' ');
      if (a == b) break;
      q.method = line.substr(0, a);
      target = line.substr(a + 1, b - a - 1);
    }
    while (at < end) {
      size_t next = in.find("\r\n", at + 2);
      std::string_view line = std::string_view(in).substr(at + 2, next - at - 2);
      size_t c = line.find(':');
      if (c != std::string_view::npos) {
        std::string k(line.substr(0, c));
        std::transform(k.begin(), k.end(), k.begin(), [](char x) { return x >= 'A' && x <= 'Z' ? char(x + 32) : x; });
        std::string_view v = line.substr(c + 1);
        while (!v.empty() && v[0] == ' ') v.remove_prefix(1);
        if (k == "content-length") length = size_t(strtoull(std::string(v).c_str(), nullptr, 10));
        else if (k == "host") host = v;
        else if (k == "origin") origin = v;
      }
      at = next;
    }
    in.erase(0, end + 4);
    if (length > size_t(1) << 30) break;
    in.reserve(length);
    while (in.size() < length) if (!more()) { closesocket(s); return; }
    q.body = in.substr(0, length);
    in.erase(0, length);

    Reply r;
    // a website could try this address too, but it knows neither the secret nor can it hide where it comes from
    if (host != host_ || (!origin.empty() && origin != "http://" + host_) || target.rfind(secret_, 0) != 0) { r.status = 404; r.type = "text/plain"; r.data = "Not here"; }
    else {
      size_t m = target.find('?');
      q.path = decoded(std::string_view(target).substr(secret_.size(), m == std::string::npos ? std::string::npos : m - secret_.size()));
      for (std::string_view rest = m == std::string::npos ? "" : std::string_view(target).substr(m + 1); !rest.empty();) {
        size_t e = rest.find('&'), i = rest.substr(0, e).find('=');
        std::string_view one = rest.substr(0, e);
        q.query[decoded(one.substr(0, i))] = i == std::string_view::npos ? "" : decoded(one.substr(i + 1));
        rest = e == std::string_view::npos ? "" : rest.substr(e + 1);
      }
      try { r = answer(q); }
      catch (std::exception& e) { r = {}; r.status = 500; r.type = "text/plain;charset=utf-8"; r.data = e.what(); }
    }
    if (r.view.empty()) r.view = r.data;
    std::string head = "HTTP/1.1 " + std::to_string(r.status) + (r.status == 200 ? " OK" : " No") + "\r\nContent-Type: " + r.type + "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n";
    if (r.gzip) head += "Content-Encoding: gzip\r\n";
    if (r.stay) {
      head += "\r\n: here\n\n";
      if (sendAll(s, head.data(), head.size())) {
        if (staying) staying(++open);
        while (recv(s, part, sizeof part, 0) > 0) {}
        if (staying) staying(--open);
      }
      break;
    }
    head += "Content-Length: " + std::to_string(r.view.size() + r.moreSize) + "\r\n\r\n";
    if (r.view.size() < 65536) { head.append(r.view); if (!sendAll(s, head.data(), head.size())) break; }
    else if (!sendAll(s, head.data(), head.size()) || !sendAll(s, r.view.data(), r.view.size())) break;
    if (r.moreSize && !sendAll(s, r.more, r.moreSize)) break;
  }
  shutdown(s, SD_SEND);
  closesocket(s);
}
}  // namespace zino::studio
