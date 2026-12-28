// Zino C++ - compiles a friendly, memory-safe subset of C++ to bytecode and runs it.
// The accepted language is real C++: the same file also builds with g++/clang/MSVC against zino.h.
#pragma once
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "core/math.h"

namespace zino::script {

// ------------------------------------------------------------------ values
struct Heap { int rc = 1; virtual ~Heap() = default; };
struct Value {
  union { int32_t i; float f; float v[3]; };
  Heap* o = nullptr;
  Value() { v[0] = v[1] = v[2] = 0; }
  Value(const Value& b) { memcpy(v, b.v, sizeof v); o = b.o; if (o) o->rc++; }
  Value(Value&& b) noexcept { memcpy(v, b.v, sizeof v); o = b.o; b.o = nullptr; }
  Value& operator=(const Value& b) { if (b.o) b.o->rc++; drop(); memcpy(v, b.v, sizeof v); o = b.o; return *this; }
  Value& operator=(Value&& b) noexcept { if (this != &b) { drop(); memcpy(v, b.v, sizeof v); o = b.o; b.o = nullptr; } return *this; }
  ~Value() { drop(); }
  static Value Int(int32_t n) { Value r; r.i = n; return r; }
  static Value Float(float n) { Value r; r.f = n; return r; }
  static Value V3(Vec3 p) { Value r; r.v[0] = p.x; r.v[1] = p.y; r.v[2] = p.z; return r; }
  static Value Str(std::string s);
  Vec3 vec() const { return {v[0], v[1], v[2]}; }
  const std::string& str() const;

 private:
  void drop() { if (o && --o->rc == 0) delete o; o = nullptr; }
};
struct StrObj : Heap { std::string s; };
struct ListObj : Heap { std::vector<Value> v; };  // vectors and structs

// ------------------------------------------------------------------ types
enum Kind : uint8_t { Void, Bool, Int, Float, String, Vec, Object, List, Struct, Stream, Any };
struct TypeInfo { Kind kind; int elem = -1; std::string name; };  // elem: list element type / struct index
using Type = int;  // index into the type table; 0..6 are the simple kinds in order

std::string numberText(float f);

// ------------------------------------------------------------------ engine API table
class Vm;
struct Fiber;
struct Call {  ///< what an API function sees
  Vm* vm;
  uint32_t self;  ///< entity that owns the running script
  Value* a;
  int n;
  Value ret;
  float sleep = -1;  ///< set >= 0 to suspend the script for that long
  void* user;
  float f(int i) const { return a[i].f; }
  int i(int k) const { return a[k].i; }
  bool b(int k) const { return a[k].i != 0; }
  Vec3 v(int k) const { return a[k].vec(); }
  uint32_t o(int k) const { return uint32_t(a[k].i); }
  const std::string& s(int k) const { return a[k].str(); }
};
struct Param { Type type; std::string name, def; };  // def: default literal, empty when required
struct ApiFn {
  std::string name, decl, doc, group;
  bool method = false, variadic = false, builtin = false;  // builtin: native builds get it from C++ itself
  Type ret = Void;
  std::vector<Param> params;  // for methods, params[0] is the object
  std::function<void(Call&)> fn;
};
/// Every function a script can call. This one table feeds the VM, zino.h, the docs and editor completion.
class Api {
 public:
  /// decl looks like "float Object.distanceTo(Object other)" or "void wait(float seconds = 1)".
  void add(const char* group, const char* decl, const char* doc, std::function<void(Call&)> fn);
  const std::vector<ApiFn>& all() const { return fns_; }
  const std::vector<int>* find(const std::string& n) const { auto it = byName_.find(n); return it == byName_.end() ? nullptr : &it->second; }
  std::string header() const;  ///< source of zino.h
  std::string json() const;    ///< for the editor

 private:
  std::vector<ApiFn> fns_;
  std::unordered_map<std::string, std::vector<int>> byName_;
};

/// Used by natively compiled scripts (zino.h); implemented by the runtime.
Value callNative(int fn, Value* args, int n);
uint32_t currentNative();

// ------------------------------------------------------------------ programs
struct Diagnostic { int line = 0, col = 0; std::string message; };
struct Ins { uint8_t op; uint8_t a; int16_t b; int32_t c; };
struct Function { std::string name; int entry = 0, params = 0, locals = 0; std::vector<int> refs; Type ret = Void; std::vector<Type> paramTypes; };
struct Program {
  std::vector<Ins> code;
  std::vector<int> lines;
  std::vector<std::string> strings;
  std::vector<Function> fns;  // fns[0] sets up the script's variables
  std::vector<TypeInfo> types;
  std::vector<std::string> globalNames;
  std::vector<Type> globalTypes;
  /// Handlers for an event: "start", "start_2", "start_3"...
  const std::vector<int>& handlers(const std::string& event) const;

 private:
  mutable std::unordered_map<std::string, std::vector<int>> handlers_;
};
std::shared_ptr<Program> compile(const std::string& source, const Api& api, std::vector<Diagnostic>& errors);

struct Frame { int fn, pc, base; };
/// Events that come from screens instead of the game.
inline bool menuEvent(const std::string& e) { return e == "onButton" || e == "onChange" || e == "onScreen"; }
struct Fiber {
  std::vector<Value> stack;
  std::vector<Frame> frames;
  float wake = 0;  ///< script clock time when it continues
  int event = 0;
  bool done = false, menu = false;
};
struct Instance {
  std::shared_ptr<Program> prog;
  std::vector<Value> globals;
  std::deque<Fiber> fibers;
  uint32_t entity = 0;
  bool started = false, dead = false;
};
class Vm {
 public:
  explicit Vm(const Api& api, void* user) : api(api), user(user) {}
  std::unique_ptr<Instance> instantiate(std::shared_ptr<Program> p, uint32_t entity);
  /// Starts every handler of `event`. Returns how many started.
  int fire(Instance& in, const std::string& event, std::vector<Value> args = {}, bool skipIfBusy = false);
  /// Continues all sleeping scripts whose time has come.
  void step(Instance& in, float now, bool menu = false);
  std::function<void(Instance&, int line, const std::string&)> onError;
  std::function<void(const std::string&)> onPrint;
  const Api& api;
  void* user;
  int budget = 4000000;  ///< instructions per script and frame before it counts as stuck
  std::string out;       ///< cout buffer

 private:
  bool run(Instance& in, Fiber& f, float now);
  std::vector<Value> refOut_;
};
}  // namespace zino::script
