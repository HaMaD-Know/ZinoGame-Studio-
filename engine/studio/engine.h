#pragma once
// The engine inside the Studio for PC: it runs on a thread of its own, draws into a picture that nobody sees, and hands
// that picture to the page.
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include "studio/server.h"

struct GLFWwindow;
namespace zino { class App; class Json; }

namespace zino::studio {

/// Memory that the page can read directly, when its window offers that: two pictures behind each other.
struct Shared { std::atomic<uint8_t*> data{nullptr}; size_t each = 0; };

class Engine {
 public:
  Engine();
  ~Engine();
  /// Call on the main thread. Returns what went wrong, or "".
  std::string start(int quality);
  /// Work from the page: one line of JSON {n, i: inputs, op, ...}, then whatever belongs to it.
  Reply work(Request& q);
  std::string renderer;  ///< the graphics card's name
  Shared shared;

 private:
  struct Gpu;
  void run(int quality, std::string& problem);
  void input(const Json& i);
  std::string frame(const Json& head, bool now, bool useShared);
  void sound(bool on);

  GLFWwindow* window_ = nullptr;
  std::unique_ptr<App> app_;
  std::unique_ptr<Gpu> gpu_;
  struct Job { const std::function<std::string()>* f; std::string out, error; bool done = false; };
  std::mutex m_, order_;
  std::condition_variable todo_, done_, turn_;
  std::deque<Job*> jobs_;
  std::thread thread_;
  bool ready_ = false, quit_ = false, sounding_ = false;
  long next_ = 0;  ///< messages arrive on several connections; this keeps them in order
  void* device_ = nullptr;
};
}  // namespace zino::studio
