#pragma once
// A small web server that only this computer can reach. The Studio's window loads its pages from it and talks to the engine
// through it. Every address begins with a secret made at the start, so other programs and websites can't use it.
#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace zino::studio {

struct Request {
  std::string method, path;                  ///< the path without the secret and without "?..."
  std::map<std::string, std::string> query;  ///< what follows "?", decoded
  std::string body;
  const std::string& arg(const std::string& k) const { static const std::string none; auto i = query.find(k); return i == query.end() ? none : i->second; }
};
struct Reply {
  int status = 200;
  std::string type = "application/json", data;
  std::string_view view;       ///< used instead of `data` for things that stay in memory
  bool gzip = false;           ///< the bytes are already compressed
  const char* more = nullptr;  ///< a second part, sent after the first without copying it
  size_t moreSize = 0;
  bool stay = false;           ///< keeps the connection open until the page leaves
};

class Server {
 public:
  std::function<Reply(Request&)> answer;  ///< called from many threads
  std::function<void(int)> staying;       ///< how many pages are open, each time that changes
  /// Returns the address of the page, or "" when no port is free.
  std::string start();

 private:
  void client(intptr_t socket);
  std::string secret_, host_;
};

std::string randomHex(int bytes);
}  // namespace zino::studio
