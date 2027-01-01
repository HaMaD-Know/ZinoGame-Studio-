#include "studio/window.h"
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
namespace zino::studio {
namespace fs = std::filesystem;

static bool spawn(const std::string& program, const std::vector<std::string>& args, const fs::path& in) {
  std::vector<char*> v{const_cast<char*>(program.c_str())};
  for (auto& s : args) v.push_back(const_cast<char*>(s.c_str()));
  v.push_back(nullptr);
  posix_spawn_file_actions_t f;
  posix_spawn_file_actions_init(&f);
  if (!in.empty()) posix_spawn_file_actions_addchdir_np(&f, in.c_str());
  pid_t p;
  const bool ok = posix_spawnp(&p, program.c_str(), &f, nullptr, v.data(), environ) == 0;
  posix_spawn_file_actions_destroy(&f);
  return ok;
}
/// Shows the page in an installed browser, as a window without tabs where that is possible.
class Browser : public Window {
 public:
  explicit Browser(bool visible) : visible_(visible) {}
  bool dialogs() const override { return false; }
  void run(const std::string& url) override {
    if (visible_) {
      bool shown = false;
      for (const char* b : {"microsoft-edge", "google-chrome", "chromium", "chromium-browser", "brave-browser"})
        if (!shown && std::system((std::string("command -v ") + b + " >/dev/null 2>&1").c_str()) == 0) shown = spawn(b, {"--app=" + url, "--user-data-dir=" + (data / "window").string(), "--start-maximized"}, {});
      if (!shown) spawn("xdg-open", {url}, {});
    }
    std::unique_lock g(m_);
    for (;;) {
      change_.wait(g, [&] { return left_ || (seen_ && open_ == 0); });
      // a page that is loaded again is gone for a moment
      if (left_ || !change_.wait_for(g, std::chrono::seconds(5), [&] { return left_ || open_ > 0; })) return;
    }
  }
  fs::path askSave(const std::string&) override { return {}; }
  fs::path askOpen() override { return {}; }
  bool share(Shared&) override { return false; }
  void leave() override { { std::lock_guard g(m_); left_ = true; } change_.notify_all(); }
  void pages(int open) override { { std::lock_guard g(m_); open_ = open; seen_ |= open > 0; } change_.notify_all(); }
  void show(const fs::path& folder) override { spawn("xdg-open", {folder.string()}, {}); }
  bool start(const fs::path& program, const std::vector<std::string>& args, const fs::path& in) override {
    while (waitpid(-1, nullptr, WNOHANG) > 0) {}
    return spawn(program.string(), args, in);
  }

 private:
  bool visible_, left_ = false, seen_ = false;
  int open_ = 0;
  std::mutex m_;
  std::condition_variable change_;
};
std::unique_ptr<Window> makeWindow(bool visible) { return std::make_unique<Browser>(visible); }
static fs::path home() { const char* h = std::getenv("HOME"); return h ? h : "."; }
fs::path documentsFolder() { std::error_code e; return fs::exists(home() / "Documents", e) ? home() / "Documents" : home(); }
fs::path dataFolder() { const char* d = std::getenv("XDG_DATA_HOME"); return (d && *d ? fs::path(d) : home() / ".local/share") / "zino-studio"; }
void tell(const std::string& problem) { std::cerr << problem << "\n"; }
}  // namespace zino::studio
