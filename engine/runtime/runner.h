// Zino Engine - runs one script on one object, either interpreted or compiled natively.
#pragma once
#include <memory>
#include <stdexcept>
#include "script/script.h"

namespace zino {

struct ScriptRunner {
  std::string id;
  virtual ~ScriptRunner() = default;
  virtual int fire(const std::string& event, const std::vector<script::Value>& args, bool skipIfBusy) = 0;
  /// `menu`: only what a screen started (buttons and the like). Those run by the wall clock, also while the game stands still.
  virtual void step(float now, bool menu = false) = 0;
  virtual void kill() = 0;
};

struct VmRunner final : ScriptRunner {
  script::Vm& vm;
  std::unique_ptr<script::Instance> in;
  VmRunner(script::Vm& vm, std::shared_ptr<script::Program> p, uint32_t entity) : vm(vm), in(vm.instantiate(std::move(p), entity)) {}
  int fire(const std::string& e, const std::vector<script::Value>& a, bool skip) override { return vm.fire(*in, e, a, skip); }
  void step(float now, bool menu) override { vm.step(*in, now, menu); }
  void kill() override { in->dead = true; }
};

// ---- scripts compiled into the program (desktop builds)
struct NativeHandler { const char* event; void (*call)(void* script, const script::Value* args); };
struct NativeScript {
  std::string id;
  void* (*create)();
  void (*destroy)(void*);
  std::vector<NativeHandler> handlers;
};
std::vector<NativeScript>& nativeScripts();
struct RegisterNative { explicit RegisterNative(NativeScript s) { nativeScripts().push_back(std::move(s)); } };
class World;
std::unique_ptr<ScriptRunner> nativeRunner(World& w, const std::string& scriptId, uint32_t entity);
}  // namespace zino
