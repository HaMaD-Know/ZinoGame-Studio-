#pragma once
// Projects, pictures and settings on disk. Games are ordinary .zino files in "Documents/Zino Games", or wherever one was opened.
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include "core/json.h"

namespace zino::studio {
namespace fs = std::filesystem;

std::string utf8(const fs::path& p);
fs::path fromUtf8(const std::string& s);
std::string readAll(const fs::path& p);
/// Writes beside the file first, so a crash or a full disk never leaves half a project. Throws with a readable message.
void writeAll(const fs::path& p, std::string_view data);
/// A name that every file system takes.
std::string safeName(const std::string& s);

class Files {
 public:
  Files(fs::path games, fs::path data);
  Json list();
  std::string load(const std::string& id);
  /// Where it was stored. New games get a file in the games folder; renamed games rename theirs there.
  fs::path save(const std::string& id, const std::string& name, std::string_view project);
  void picture(const std::string& id, std::string_view jpeg);
  std::string picture(const std::string& id);
  void remove(const std::string& id);
  std::string open(const fs::path& file);  ///< the ID of a file anywhere on this computer
  Json settings();
  void set(const Json& values);
  const fs::path games, data;

 private:
  struct Game { std::string id; fs::path file; };
  void scan();
  void store();
  Game* find(const std::string& id);
  bool inside(const fs::path& p) const;
  fs::path unique(const std::string& name, const fs::path& now) const;
  std::vector<Game> all_;
  std::set<std::string> kept_;  ///< files whose earlier state was put aside since the start
  Json settings_ = Json::object();
  std::mutex m_;
};

/// The Studio's pages, packed behind the program by tools/studio_pack.mjs, or a folder while developing.
class Pages {
 public:
  bool open(const std::string& folder);
  struct Page { std::string_view data; bool gzip = false; std::string own; };
  bool get(const std::string& path, Page& out) const;

 private:
  std::string folder_, pack_;
  struct Part { size_t at, size; bool gzip; };
  std::map<std::string, Part> index_;
};
fs::path thisProgram();
}  // namespace zino::studio
