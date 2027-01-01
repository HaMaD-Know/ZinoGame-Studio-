#pragma once
// The Studio's window on each system, and what only the system can do: file dialogs and the shared picture memory.
#include <filesystem>
#include <functional>
#include <string>
#include "core/json.h"
#include "studio/engine.h"

namespace zino::studio {
class Window {
 public:
  virtual ~Window() = default;
  virtual bool dialogs() const = 0;
  /// Shows the page and returns when the Studio should end.
  virtual void run(const std::string& url) = 0;
  virtual std::filesystem::path askSave(const std::string& name) = 0;  ///< empty when cancelled
  virtual std::filesystem::path askOpen() = 0;
  virtual bool share(Shared& s) = 0;  ///< gives the page the engine's picture memory
  virtual void leave() = 0;           ///< the page has saved everything and may go
  virtual void pages(int open) = 0;
  virtual void show(const std::filesystem::path& folder) = 0;
  virtual bool start(const std::filesystem::path& program, const std::vector<std::string>& args, const std::filesystem::path& in) = 0;

  std::function<Json()> settings;
  std::function<void(const Json&)> keep;
  std::filesystem::path data, webview;
  const void* loader = nullptr;  ///< WebView2Loader.dll from the pack
  size_t loaderSize = 0;
};
std::unique_ptr<Window> makeWindow(bool visible);
std::filesystem::path documentsFolder();
std::filesystem::path dataFolder();
void tell(const std::string& problem);
}  // namespace zino::studio
