// Scripts compiled into the program. Each running handler gets its own stack, so wait() works like in the interpreter.
#include "runtime/world.h"
#ifndef __EMSCRIPTEN__
#include <cxxabi.h>
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#else
#include <ucontext.h>
#endif
#endif

namespace zino {
std::vector<NativeScript>& nativeScripts() { static std::vector<NativeScript> v; return v; }

#ifdef __EMSCRIPTEN__
std::unique_ptr<ScriptRunner> nativeRunner(World&, const std::string&, uint32_t) { return nullptr; }
#else
namespace {
struct Stop {};  // unwinds a handler whose object is gone
struct Task {
  const NativeHandler* h;
  void* script;
  std::vector<script::Value> args;
  float wake = -1;
  bool started = false, done = false, stop = false, menu = false;
  std::string error;
#if defined(_WIN32)
  void *fiber = nullptr, *back = nullptr;
#else
  ucontext_t ctx{}, back{};
  std::unique_ptr<char[]> stack;
#endif
};
thread_local Task* tTask = nullptr;
thread_local World* tWorld = nullptr;
thread_local uint32_t tEntity = 0;

void body(Task* t) {
  try { t->h->call(t->script, t->args.data()); }
  catch (Stop&) {}
  catch (std::exception& e) { t->error = e.what(); }
  t->done = true;
}
#if defined(_WIN32)
void CALLBACK entry(void* p) { auto* t = static_cast<Task*>(p); body(t); SwitchToFiber(t->back); }
void enter(Task& t) {
  static thread_local void* main = ConvertThreadToFiber(nullptr);
  if (!t.fiber) t.fiber = CreateFiber(256 * 1024, entry, &t);
  t.back = main;
  SwitchToFiber(t.fiber);
}
void leave(Task& t) { SwitchToFiber(t.back); }
void release(Task& t) { if (t.fiber) DeleteFiber(t.fiber); t.fiber = nullptr; }
#else
void entry() { body(tTask); swapcontext(&tTask->ctx, &tTask->back); }
void enter(Task& t) {
  if (!t.started) {
    constexpr size_t kStack = 256 * 1024;
    t.stack.reset(new char[kStack]);
    getcontext(&t.ctx);
    t.ctx.uc_stack.ss_sp = t.stack.get();
    t.ctx.uc_stack.ss_size = kStack;
    t.ctx.uc_link = nullptr;
    makecontext(&t.ctx, entry, 0);
  }
  t.started = true;
  swapcontext(&t.back, &t.ctx);
}
void leave(Task& t) { swapcontext(&t.ctx, &t.back); }
void release(Task&) {}
#endif

struct NativeRunner final : ScriptRunner {
  World& w;
  const NativeScript& s;
  uint32_t entity;
  void* obj;
  std::vector<std::unique_ptr<Task>> tasks;
  bool dead = false;
  struct Scope {  // who is running; nests when one script triggers another
    Task* t; World* w; uint32_t e;
    Scope(Task* nt, World* nw, uint32_t ne) : t(tTask), w(tWorld), e(tEntity) { tTask = nt; tWorld = nw; tEntity = ne; }
    ~Scope() { tTask = t; tWorld = w; tEntity = e; }
  };
  NativeRunner(World& w, const NativeScript& s, uint32_t e) : w(w), s(s), entity(e) { Scope k(nullptr, &w, e); obj = s.create(); }
  ~NativeRunner() override {
    for (auto& t : tasks) { if (t->started && !t->done) { t->stop = true; resume(*t); } release(*t); }
    Scope k(nullptr, &w, entity);
    s.destroy(obj);
  }
  void resume(Task& t) {
    Scope k(&t, &w, entity);
    enter(t);
    if (!t.error.empty()) { Obj* o = w.get(entity); w.log("error", (o ? o->e.name + ": " : "") + t.error, s.id); }
  }
  int fire(const std::string& ev, const std::vector<script::Value>& args, bool skip) override {
    int n = 0;
    if (dead) return 0;
    for (auto& h : s.handlers) {
      if (ev != h.event) continue;
      if (skip) { bool busy = false; for (auto& t : tasks) busy |= t->h == &h && !t->done; if (busy) continue; }
      if (tasks.size() >= 200) break;
      auto t = std::make_unique<Task>();
      t->h = &h;
      t->script = obj;
      t->args = args;
      t->menu = script::menuEvent(ev);
      tasks.push_back(std::move(t));
      n++;
    }
    return n;
  }
  void step(float now, bool menu) override {
    size_t n = tasks.size();
    for (size_t i = 0; i < n && !dead; i++) if (!tasks[i]->done && tasks[i]->menu == menu && tasks[i]->wake <= now) resume(*tasks[i]);
    for (size_t i = 0; i < tasks.size();) if (tasks[i]->done) { release(*tasks[i]); tasks.erase(tasks.begin() + long(i)); } else i++;
  }
  void kill() override { dead = true; }
};
}  // namespace

std::unique_ptr<ScriptRunner> nativeRunner(World& w, const std::string& id, uint32_t entity) {
  for (auto& s : nativeScripts()) if (s.id == id) return std::make_unique<NativeRunner>(w, s, entity);
  return nullptr;
}

// ---- called from generated zino.h
namespace script { Value callNative(int id, Value* a, int n) {
  if (!tWorld) return {};
  if (tTask && tTask->stop) return {};
  const ApiFn& f = tWorld->api().all()[size_t(id)];
  Call c;
  c.vm = nullptr;
  c.self = tEntity;
  c.a = a;
  c.n = n;
  c.user = tWorld;
  f.fn(c);
  if (tTask) {
    bool gone = !tWorld->get(tEntity);
    if (c.sleep >= 0 && !gone) { tTask->wake = (tTask->menu ? tWorld->menuTime() : tWorld->time) + c.sleep; leave(*tTask); gone = tTask->stop; }
    if (gone && !std::uncaught_exceptions()) throw Stop();
  }
  return std::move(c.ret);
}
uint32_t currentNative() { return tEntity; } }
#endif

std::string nativeSource(const Json& project, const script::Api& api, std::vector<std::string>& problems) {
  std::string o = "// Generated from the project's scripts. Do not edit.\n#include \"zino.h\"\n#include \"runtime/runner.h\"\nnamespace zino::game {\n";
  int k = 0;
  for (auto& s : project["scripts"].items()) {
    std::vector<script::Diagnostic> errs;
    std::string code = s["code"].str(), name = "Script" + std::to_string(++k), body;
    auto p = script::compile(code, api, errs);
    for (auto& e : errs) problems.push_back(s["name"].str() + ":" + std::to_string(e.line) + ": " + e.message);
    if (!p) continue;
    for (size_t i = 0; i < code.size();) {  // drop #include lines, keep line numbers
      size_t e = std::min(code.find('\n', i), code.size());
      std::string line = code.substr(i, e - i);
      size_t f = line.find_first_not_of(" \t");
      body += (f != std::string::npos && line[f] == '#' ? "" : line) + "\n";
      i = e + 1;
    }
    o += "struct " + name + " : Script {\n#line 1 \"" + s["name"].str() + ".cpp\"\n" + body + "};\nstatic RegisterNative reg" + name + "({" + Json(s["id"].str()).dump() + ", [] { return static_cast<void*>(new " + name + "); }, [](void* p) { delete static_cast<" + name + "*>(p); }, {\n";
    static const std::pair<const char*, const char*> events[] = {{"start", ""}, {"update", "a[0].f"}, {"onCollision", "Object(uint32_t(a[0].i))"}, {"onCollisionEnd", "Object(uint32_t(a[0].i))"}, {"onTrigger", "Object(uint32_t(a[0].i))"}, {"onTriggerEnd", "Object(uint32_t(a[0].i))"}, {"onClick", ""}, {"onMessage", "string(a[0].str())"}, {"onKey", "string(a[0].str())"}, {"onDestroy", ""}, {"onButton", "string(a[0].str())"}, {"onScreen", "string(a[0].str())"}, {"onChange", "string(a[0].str()), a[1].f"}};
    for (auto& [ev, arg] : events)
      for (int h : p->handlers(ev)) o += "  {\"" + std::string(ev) + "\", [](void* p, const Value* a) { (void)a; static_cast<" + name + "*>(p)->" + p->fns[size_t(h)].name + "(" + (p->fns[size_t(h)].params ? arg : "") + "); }},\n";
    o += "}});\n";
  }
  return o + "}  // namespace zino::game\n";
}
}  // namespace zino
