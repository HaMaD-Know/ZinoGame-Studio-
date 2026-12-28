// Bytecode interpreter, script instances, and the API table.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "script/ops.h"
#include "script/script.h"

namespace zino::script {

Value Value::Str(std::string s) { Value r; auto* o = new StrObj; o->s = std::move(s); r.o = o; return r; }
const std::string& Value::str() const { static const std::string e; return o ? static_cast<StrObj*>(o)->s : e; }

std::string numberText(float f) {
  if (!std::isfinite(f)) return std::isnan(f) ? "nan" : f > 0 ? "infinity" : "-infinity";
  char b[64];
  snprintf(b, sizeof b, "%.3f", f);
  std::string s = b;
  while (s.back() == '0') s.pop_back();
  if (s.back() == '.') s.pop_back();
  return s == "-0" ? "0" : s;
}

namespace {
struct Halt { std::string msg; };
ListObj* own(Value& v) {  // copy-on-write: vectors and structs are values, as in C++
  auto* l = static_cast<ListObj*>(v.o);
  if (!l) { l = new ListObj; v.o = l; return l; }
  if (l->rc > 1) { auto* n = new ListObj; n->v = l->v; l->rc--; v.o = n; return n; }
  return l;
}
const std::vector<Value>& items(const Value& v) { static const std::vector<Value> e; return v.o ? static_cast<ListObj*>(v.o)->v : e; }
std::string vecText(const Value& v) { return "(" + numberText(v.v[0]) + ", " + numberText(v.v[1]) + ", " + numberText(v.v[2]) + ")"; }
int32_t wrap(int64_t v) { return int32_t(uint32_t(uint64_t(v))); }
int32_t toInt(float f) { return std::isnan(f) ? 0 : f >= 2147483648.f ? INT32_MAX : f <= -2147483648.f ? INT32_MIN : int32_t(f); }
uint32_t shuffleRand() { static Rng r(7); return r.next(); }
bool same(const Value& a, const Value& b, int type) {
  if (type == Float) return a.f == b.f;
  if (type == String) return a.str() == b.str();
  if (type == Vec) return a.vec() == b.vec();
  return a.i == b.i;
}
}  // namespace

std::unique_ptr<Instance> Vm::instantiate(std::shared_ptr<Program> p, uint32_t entity) {
  auto in = std::make_unique<Instance>();
  in->prog = p;
  in->entity = entity;
  in->globals.resize(p->globalNames.size());
  Fiber f;
  f.stack.resize(size_t(p->fns[0].locals) + 32);
  f.stack.resize(size_t(p->fns[0].locals));
  f.frames.push_back({0, p->fns[0].entry, 0});
  run(*in, f, 0);
  return in;
}
int Vm::fire(Instance& in, const std::string& ev, std::vector<Value> args, bool skipIfBusy) {
  int n = 0;
  if (in.dead) return 0;
  for (int h : in.prog->handlers(ev)) {
    if (skipIfBusy) { bool busy = false; for (auto& f : in.fibers) busy |= f.event == h && !f.done; if (busy) continue; }
    if (in.fibers.size() >= 200) break;  // runaway events
    Fiber f;
    f.event = h;
    f.stack = args;
    f.stack.resize(size_t(std::max(in.prog->fns[h].locals, in.prog->fns[h].params)));
    f.frames.push_back({h, in.prog->fns[h].entry, 0});
    f.wake = -1;
    f.menu = menuEvent(ev);
    in.fibers.push_back(std::move(f));
    n++;
  }
  return n;
}
void Vm::step(Instance& in, float now, bool menu) {
  size_t count = in.fibers.size();  // scripts started during this step run next time
  for (size_t i = 0; i < count && !in.dead; i++) {
    Fiber& f = in.fibers[i];
    if (!f.done && f.menu == menu && f.wake <= now) f.done = run(in, f, now);
  }
  while (!in.fibers.empty() && in.fibers.front().done) in.fibers.pop_front();
  if (in.fibers.size() > 32) in.fibers.erase(std::remove_if(in.fibers.begin(), in.fibers.end(), [](auto& f) { return f.done; }), in.fibers.end());
}

bool Vm::run(Instance& in, Fiber& fb, float now) {
  const Program& pr = *in.prog;
  std::vector<Value>& st = fb.stack;
  Frame fr = fb.frames.back();
  const Ins* code = pr.code.data();
  int pc = fr.pc, base = fr.base, left = budget;
  Value* ref = nullptr;
  auto top = [&](int k = 0) -> Value& { return st[st.size() - 1 - size_t(k)]; };
  auto push = [&](Value v) { st.push_back(std::move(v)); };
  auto pop = [&]() { Value v = std::move(st.back()); st.pop_back(); return v; };
  auto text = [&](Value& v, std::string s) { v = Value::Str(std::move(s)); };
#define BINI(expr) { int32_t b = st.back().i; st.pop_back(); int32_t a = st.back().i; if (in_.a) std::swap(a, b); st.back().i = (expr); break; }
#define BINF(expr) { float b = st.back().f; st.pop_back(); float a = st.back().f; if (in_.a) std::swap(a, b); st.back().f = (expr); break; }
#define CMPF(expr) { float b = st.back().f; st.pop_back(); float a = st.back().f; if (in_.a) std::swap(a, b); st.back().i = (expr); break; }
#define BINV(op) { Vec3 b = st.back().vec(); st.pop_back(); st.back() = Value::V3(st.back().vec() op b); break; }
  try {
    for (;;) {
      if (--left < 0) throw Halt{"This code ran for too long without a pause. Loops that never end need a wait(...) or nextFrame() inside."};
      const Ins in_ = code[pc++];
      switch (Op(in_.op)) {
        case NOP: case NOWAITLOOP: break;
        case PUSHI: push(Value::Int(in_.c)); break;
        case PUSHF: { Value v; v.i = in_.c; push(std::move(v)); break; }
        case PUSHS: push(Value::Str(pr.strings[in_.c])); break;
        case PUSHNIL: push({}); break;
        case PUSHLIST: { Value v; v.o = new ListObj; push(std::move(v)); break; }
        case LOADL: push(Value(st[size_t(base + in_.c)])); break;
        case LOADG: push(Value(in.globals[in_.c])); break;
        case STOREL: if (code[pc].op == POP) { pc++; st[size_t(base + in_.c)] = pop(); } else st[size_t(base + in_.c)] = st.back(); break;
        case STOREG: if (code[pc].op == POP) { pc++; in.globals[in_.c] = pop(); } else in.globals[in_.c] = st.back(); break;
        case POP: st.pop_back(); break;
        case DUP: push(Value(st.back())); break;
        case SLIDE: { Value v = pop(); st.resize(st.size() - size_t(in_.c)); push(std::move(v)); break; }
        case REFL: ref = &st[size_t(base + in_.c)]; break;
        case REFG: ref = &in.globals[in_.c]; break;
        case REFFIELD: { auto* l = own(*ref); if (size_t(in_.c) >= l->v.size()) l->v.resize(size_t(in_.c) + 1); ref = &l->v[in_.c]; break; }
        case REFIDX: {
          int i = top(in_.c).i;
          auto* l = own(*ref);
          if (i < 0 || i >= int(l->v.size())) throw Halt{"Position " + std::to_string(i) + " is outside the vector (it has " + std::to_string(l->v.size()) + " items)"};
          ref = &l->v[i];
          break;
        }
        case LOADREF: { Value v = *ref; push(std::move(v)); break; }
        case STOREREF: *ref = st.back(); break;
        case LOADCOMP: { float f = ref->v[in_.c]; push(Value::Float(f)); break; }
        case STORECOMP: ref->v[in_.c] = st.back().f; break;
        case FIELD: { Value v = pop(); auto& l = items(v); push(size_t(in_.c) < l.size() ? l[in_.c] : Value()); break; }
        case COMP: { float f = st.back().v[in_.c]; st.back() = Value::Float(f); break; }
        case INDEX: {
          int i = pop().i;
          Value v = pop();
          auto& l = items(v);
          if (i < 0 || i >= int(l.size())) throw Halt{"Position " + std::to_string(i) + " is outside the vector (it has " + std::to_string(l.size()) + " items)"};
          push(l[i]);
          break;
        }
        case MKVEC: {
          if (in_.c == 1) { float f = st.back().f; st.back() = Value::V3({f, f, f}); break; }
          float z = pop().f, y = pop().f, x = pop().f;
          push(Value::V3({x, y, z}));
          break;
        }
        case MKLIST: {
          auto* l = new ListObj;
          l->v.assign(std::make_move_iterator(st.end() - in_.c), std::make_move_iterator(st.end()));
          st.resize(st.size() - size_t(in_.c));
          Value v;
          v.o = l;
          push(std::move(v));
          break;
        }
        case I2F: { Value& v = top(in_.c); v.f = float(v.i); break; }
        case F2I: { Value& v = top(in_.c); v.i = toInt(v.f); break; }
        case I2B: st.back().i = st.back().i != 0; break;
        case F2B: st.back().i = st.back().f != 0; break;
        case I2S: { Value& v = top(in_.c); text(v, std::to_string(v.i)); break; }
        case F2S: { Value& v = top(in_.c); text(v, numberText(v.f)); break; }
        case B2S: { Value& v = top(in_.c); text(v, v.i ? "true" : "false"); break; }
        case V2S: { Value& v = top(in_.c); text(v, vecText(v)); break; }
        case O2S: { Value& v = top(in_.c); text(v, "Object#" + std::to_string(uint32_t(v.i))); break; }
        case ADDI: BINI(wrap(int64_t(a) + b))
        case SUBI: BINI(wrap(int64_t(a) - b))
        case MULI: BINI(wrap(int64_t(a) * b))
        case DIVI: { int32_t b = pop().i, a = st.back().i; if (!b) throw Halt{"Can't divide by zero"}; st.back().i = b == -1 ? wrap(-int64_t(a)) : a / b; break; }
        case MODI: { int32_t b = pop().i, a = st.back().i; if (!b) throw Halt{"Can't divide by zero"}; st.back().i = b == -1 ? 0 : a % b; break; }
        case NEGI: st.back().i = wrap(-int64_t(st.back().i)); break;
        case ADDF: BINF(a + b)
        case SUBF: BINF(a - b)
        case MULF: BINF(a * b)
        case DIVF: BINF(a / b)
        case NEGF: st.back().f = -st.back().f; break;
        case ADDV: BINV(+)
        case SUBV: BINV(-)
        case MULV: BINV(*)
        case DIVV: BINV(/)
        case SCALEV: { Value b = pop(), a = pop(); push(in_.a ? Value::V3(b.vec() * a.f) : Value::V3(a.vec() * b.f)); break; }
        case DIVVF: { float f = pop().f; st.back() = Value::V3(st.back().vec() / f); break; }
        case NEGV: st.back() = Value::V3(-st.back().vec()); break;
        case ADDS: { Value b = pop(); if (st.back().o && st.back().o->rc == 1) static_cast<StrObj*>(st.back().o)->s += b.str(); else text(st.back(), st.back().str() + b.str()); if (st.back().str().size() > 1000000) throw Halt{"This text got too long"}; break; }
        case LTI: BINI(a < b)
        case LEI: BINI(a <= b)
        case EQI: BINI(a == b)
        case LTF: CMPF(a < b)
        case LEF: CMPF(a <= b)
        case EQF: CMPF(a == b)
        case EQS: { Value b = pop(); bool r = st.back().str() == b.str(); st.back() = Value::Int(r); break; }
        case LTS: { Value b = pop(); bool r = in_.a ? b.str() < st.back().str() : st.back().str() < b.str(); st.back() = Value::Int(r); break; }
        case EQV: { Value b = pop(); bool r = st.back().vec() == b.vec(); st.back() = Value::Int(r); break; }
        case NOT: st.back().i = !st.back().i; break;
        case ANDB: BINI(a & b)
        case ORB: BINI(a | b)
        case XORB: BINI(a ^ b)
        case SHL: BINI(int32_t(uint32_t(a) << (b & 31)))
        case SHR: BINI(a >> (b & 31))
        case NOTB: st.back().i = ~st.back().i; break;
        case JMP: pc = in_.c; break;
        case JF: if (!pop().i) pc = in_.c; break;
        case JT: if (pop().i) pc = in_.c; break;
        case JFK: if (!st.back().i) pc = in_.c; break;
        case JTK: if (st.back().i) pc = in_.c; break;
        case CALL: {
          const Function& f = pr.fns[in_.c];
          if (fb.frames.size() > 250) throw Halt{"'" + f.name + "' keeps calling itself without stopping"};
          fb.frames.back().pc = pc;
          base = int(st.size()) - f.params;
          st.resize(size_t(base + std::max(f.locals, f.params)));
          fb.frames.push_back({in_.c, f.entry, base});
          pc = f.entry;
          break;
        }
        case RET: {
          Value r;
          if (in_.c) r = pop();
          const Function& f = pr.fns[fb.frames.back().fn];
          if (!f.refs.empty()) { refOut_.clear(); for (int k : f.refs) refOut_.push_back(std::move(st[size_t(base + k)])); }
          st.resize(size_t(base));
          fb.frames.pop_back();
          if (fb.frames.empty()) return true;
          pc = fb.frames.back().pc;
          base = fb.frames.back().base;
          if (in_.c) push(std::move(r));
          break;
        }
        case REFOUT: push(size_t(in_.c) < refOut_.size() ? refOut_[in_.c] : Value()); break;
        case CALLAPI: {
          const ApiFn& f = api.all()[in_.c];
          Call c;
          c.vm = this;
          c.self = in.entity;
          c.n = in_.b;
          c.a = st.data() + st.size() - in_.b;
          c.user = user;
          f.fn(c);
          st.resize(st.size() - size_t(in_.b));
          if (f.ret != Void) push(std::move(c.ret));
          if (in.dead) return true;
          if (c.sleep >= 0) {
            fb.frames.back().pc = pc;
            fb.wake = now + c.sleep;
            return false;
          }
          break;
        }
        case PRINT: out += pop().str(); break;
        case ENDL: if (onPrint) onPrint(out); out.clear(); break;
        case LSIZE: { int n = int(items(st.back()).size()); st.back() = Value::Int(n); break; }
        case LBACK: case LFRONT: {
          Value v = pop();
          auto& l = items(v);
          if (l.empty()) throw Halt{"The vector is empty"};
          push(in_.op == LBACK ? l.back() : l.front());
          break;
        }
        case LPUSH: { auto* l = own(*ref); if (l->v.size() > 200000) throw Halt{"This vector got too big"}; l->v.push_back(st.back()); break; }
        case LPOP: { auto* l = own(*ref); if (l->v.empty()) throw Halt{"Can't pop_back() from an empty vector"}; l->v.pop_back(); break; }
        case LCLEAR: own(*ref)->v.clear(); break;
        case LREMOVE: {
          auto* l = own(*ref);
          int i = st.back().i;
          if (i < 0 || i >= int(l->v.size())) throw Halt{"Position " + std::to_string(i) + " is outside the vector (it has " + std::to_string(l->v.size()) + " items)"};
          l->v.erase(l->v.begin() + i);
          break;
        }
        case LINSERT: {
          auto* l = own(*ref);
          int i = top(1).i;
          if (i < 0 || i > int(l->v.size())) throw Halt{"Position " + std::to_string(i) + " is outside the vector (it has " + std::to_string(l->v.size()) + " items)"};
          l->v.insert(l->v.begin() + i, st.back());
          break;
        }
        case LINDEXOF: {
          Value x = pop(), v = pop();
          auto& l = items(v);
          int r = -1;
          for (size_t i = 0; i < l.size() && r < 0; i++) if (same(l[i], x, in_.c)) r = int(i);
          push(Value::Int(r));
          break;
        }
        case LSORT: {
          auto& l = own(*ref)->v;
          if (in_.c == Float) std::stable_sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.f < b.f; });
          else if (in_.c == String) std::stable_sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.str() < b.str(); });
          else std::stable_sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.i < b.i; });
          break;
        }
        case LSHUFFLE: { auto& l = own(*ref)->v; for (size_t i = l.size(); i > 1; i--) std::swap(l[i - 1], l[shuffleRand() % i]); break; }
        case LRESIZE: { Value x = pop(); int n = pop().i; if (n < 0 || n > 200000) throw Halt{"A vector can't have " + std::to_string(n) + " items"}; auto* l = own(st.back()); l->v.assign(size_t(n), x); break; }
        case SSIZE: { int n = int(st.back().str().size()); st.back() = Value::Int(n); break; }
        case SSUB: { int n = pop().i, p = pop().i; const std::string& s = st.back().str(); std::string r = p < 0 || p > int(s.size()) ? "" : s.substr(size_t(p), n < 0 ? std::string::npos : size_t(n)); text(st.back(), std::move(r)); break; }
        case SUPPER: case SLOWER: { std::string s = st.back().str(); for (auto& c : s) c = char(in_.op == SUPPER ? toupper((unsigned char)c) : tolower((unsigned char)c)); text(st.back(), std::move(s)); break; }
        case SHAS: { Value b = pop(); bool r = st.back().str().find(b.str()) != std::string::npos; st.back() = Value::Int(r); break; }
      }
    }
  } catch (Halt& h) {
    if (onError) onError(in, pr.lines[size_t(pc - 1)], h.msg);
    fb.frames.clear();
    st.clear();
    return true;
  }
}

// ---------------------------------------------------------------- API table
void Api::add(const char* group, const char* decl, const char* doc, std::function<void(Call&)> fn) {
  ApiFn f;
  f.decl = decl;
  f.doc = doc;
  f.builtin = *group == '*';
  f.group = group + (f.builtin ? 1 : 0);
  f.fn = std::move(fn);
  const char* p = decl;
  auto ws = [&] { while (*p == ' ') p++; };
  auto word = [&] { ws(); std::string w; while (isalnum((unsigned char)*p) || *p == '_') w += *p++; return w; };
  auto type = [](const std::string& w) { static const char* n[] = {"void", "bool", "int", "float", "string", "vec3", "Object"}; for (int i = 0; i < 7; i++) if (w == n[i]) return Type(i); return Type(Any); };
  f.ret = type(word());
  f.name = word();
  if (*p == '.') { p++; f.name = word(); f.method = true; f.params.push_back({Object, "self", ""}); }
  ws();
  if (*p == '(') p++;
  for (ws(); *p && *p != ')'; ws()) {
    std::string t = word();
    if (!strncmp(p, "...", 3)) { p += 3; f.variadic = true; word(); continue; }
    Param q{type(t), word(), ""};
    ws();
    if (*p == '=') {
      p++;
      ws();
      if (*p == '"') { do q.def += *p++; while (*p != '"'); q.def += *p++; }
      else while (*p && *p != ',' && *p != ')') q.def += *p++;
    }
    f.params.push_back(q);
    ws();
    if (*p == ',') p++;
  }
  byName_[f.name].push_back(int(fns_.size()));
  fns_.push_back(std::move(f));
}

static std::string quoteJson(const std::string& s) { std::string o = "\""; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; } return o + "\""; }
std::string Api::json() const {
  std::string o = "[";
  for (auto& f : fns_) o += (o.size() > 1 ? ",\n" : "") + std::string("{\"name\":") + quoteJson(f.name) + ",\"decl\":" + quoteJson(f.decl) + ",\"doc\":" + quoteJson(f.doc) + ",\"group\":" + quoteJson(f.group) + ",\"method\":" + (f.method ? "true" : "false") + "}";
  return o + "]\n";
}
extern const char* kHeaderPreamble;
std::string Api::header() const {
  static const char* tn[] = {"void", "bool", "int", "float", "string", "vec3", "Object", "", "", "", "string"};
  auto wrap = [](int t, const std::string& n) { return t == String || t == Any ? "Value::Str(" + n + ")" : t == Float ? "Value::Float(" + n + ")" : t == Vec ? "Value::V3(" + n + ")" : t == Object ? "Value::Int(int(" + n + ".id))" : "Value::Int(" + n + ")"; };
  auto unwrap = [](int t) { return t == Void ? "" : t == String ? ".str()" : t == Float ? ".f" : t == Vec ? ".vec()" : t == Bool ? ".i != 0" : ".i"; };
  std::string decls, methods, frees;
  for (size_t id = 0; id < fns_.size(); id++) {
    const ApiFn& f = fns_[id];
    if (f.builtin) continue;  // already provided by the preamble or <cmath>
    std::string sig, call, pass;
    for (size_t i = f.method ? 1 : 0; i < f.params.size(); i++) {
      auto& q = f.params[i];
      bool any = q.type == Any;
      sig += (sig.empty() ? "" : ", ") + std::string(q.type == String ? "const string&" : any ? "const Text&" : tn[q.type]) + " " + q.name + (q.def.empty() ? "" : " = " + q.def + (q.type == Float && q.def.find('.') != std::string::npos ? "f" : ""));
      call += (i ? ", " : "") + wrap(q.type, any ? q.name + ".s" : q.name);
      pass += (pass.empty() ? "" : ", ") + q.name;
    }
    std::string ret = f.ret == Void ? "" : "return ", r = f.ret == Object ? "Object(uint32_t(" : "", re = f.ret == Object ? "))" : f.ret == String ? "" : "";
    std::string doc = "  /// " + f.doc + "\n";
    if (f.method) {
      methods += doc + "  " + tn[f.ret] + " " + f.name + "(" + sig + ") const { Value args_[] = {Value::Int(int(id))" + call + "}; " + ret + r + "native::call(" + std::to_string(id) + ", args_, " + std::to_string(f.params.size()) + ")" + unwrap(f.ret) + re + "; }\n";
      frees += "inline " + std::string(tn[f.ret]) + " " + f.name + "(" + sig + ") { " + ret + "native::current()." + f.name + "(" + pass + "); }\n";
    } else if (f.variadic) {
      frees += doc.substr(2) + "template <class... A> void " + f.name + "(const A&... a) { Value v[] = {Value::Str(Text(a).s)...}; native::call(" + std::to_string(id) + ", v, int(sizeof...(a))); }\n";
    } else {
      frees += doc.substr(2) + "inline " + tn[f.ret] + " " + f.name + "(" + sig + ") { " + (f.params.empty() ? "" : "Value args_[] = {" + call + "}; ") + ret + r + "native::call(" + std::to_string(id) + ", " + (f.params.empty() ? "nullptr" : "args_") + ", " + std::to_string(f.params.size()) + ")" + unwrap(f.ret) + re + "; }\n";
    }
  }
  std::string h = kHeaderPreamble;
  auto put = [&](const char* tag, const std::string& s) { size_t p = h.find(tag); h.replace(p, strlen(tag), s); };
  put("//@METHODS\n", methods);
  put("//@FUNCTIONS\n", frees);
  return h;
}

const char* kHeaderPreamble = R"HDR(// zino.h - Zino Engine scripting API for native C++ builds.
// Generated from the engine's API table (zino_player --header). Do not edit by hand.
#pragma once
#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>
#include "script/script.h"

namespace zino::game {
using vec3 = zino::Vec3;
using script::Value;
using std::sin, std::cos, std::tan, std::asin, std::acos, std::atan, std::atan2, std::sqrt, std::pow, std::floor, std::ceil, std::round, std::exp, std::log, std::abs;
using zino::length, zino::normalize, zino::dot, zino::cross, zino::lerp, zino::radians, zino::degrees;

/// Text. Works like std::string, with whole-number sizes and a few friendly helpers.
struct string : std::string {
  using std::string::string;
  string() = default;
  string(const std::string& s) : std::string(s) {}
  int size() const { return int(std::string::size()); }
  int length() const { return size(); }
  string substr(int p, int n = -1) const { return p < 0 || p > size() ? string() : string(std::string::substr(size_t(p), n < 0 ? npos : size_t(n))); }
  bool contains(const std::string& s) const { return find(s) != npos; }
  string upper() const { string r = *this; for (auto& c : r) c = char(toupper((unsigned char)c)); return r; }
  string lower() const { string r = *this; for (auto& c : r) c = char(tolower((unsigned char)c)); return r; }
};
/// List of values. Works like std::vector, but reports bad positions instead of crashing.
template <class T> struct vector : std::vector<T> {
  using B = std::vector<T>;
  using B::B;
  int size() const { return int(B::size()); }
  decltype(auto) operator[](int i) { check(i); return B::operator[](size_t(i)); }
  decltype(auto) operator[](int i) const { check(i); return B::operator[](size_t(i)); }
  void pop_back() { if (B::empty()) throw std::out_of_range("Can't pop_back() from an empty vector"); B::pop_back(); }
  void removeAt(int i) { check(i); B::erase(B::begin() + i); }
  void insertAt(int i, const T& v) { if (i < 0 || i > size()) check(size()); B::insert(B::begin() + i, v); }
  int indexOf(const T& v) const { auto it = std::find(B::begin(), B::end(), v); return it == B::end() ? -1 : int(it - B::begin()); }
  bool contains(const T& v) const { return indexOf(v) >= 0; }
  void sort() { std::stable_sort(B::begin(), B::end()); }
  void shuffle() { static std::mt19937 r(7); std::shuffle(B::begin(), B::end(), r); }
 private:
  void check(int i) const { if (i < 0 || i >= size()) throw std::out_of_range("Position " + std::to_string(i) + " is outside the vector (it has " + std::to_string(size()) + " items)"); }
};

struct Object;
inline string str(float v) { return script::numberText(v); }
inline string str(double v) { return script::numberText(float(v)); }
inline string str(int v) { return std::to_string(v); }
inline string str(bool v) { return v ? "true" : "false"; }
inline string str(const std::string& v) { return v; }
inline string str(const char* v) { return v; }
inline string str(const vec3& v) { return "(" + script::numberText(v.x) + ", " + script::numberText(v.y) + ", " + script::numberText(v.z) + ")"; }
string str(const Object& o);
template <class N, class = std::enable_if_t<std::is_arithmetic_v<N>>> string operator+(const string& a, N b) { string r = a; r += str(b); return r; }
template <class N, class = std::enable_if_t<std::is_arithmetic_v<N>>> string operator+(N a, const string& b) { string r = str(a); r += b; return r; }
inline string operator+(const string& a, const string& b) { return string(static_cast<const std::string&>(a) + static_cast<const std::string&>(b)); }
inline string operator+(const string& a, const char* b) { return string(static_cast<const std::string&>(a) + b); }
inline string operator+(const char* a, const string& b) { return string(a + static_cast<const std::string&>(b)); }
struct Text { string s; template <class T> Text(const T& v) : s(str(v)) {} };

template <class A, class B> auto min(A a, B b) { using C = std::common_type_t<A, B>; return C(a) < C(b) ? C(a) : C(b); }
template <class A, class B> auto max(A a, B b) { using C = std::common_type_t<A, B>; return C(a) > C(b) ? C(a) : C(b); }
template <class A, class B, class C> auto clamp(A v, B lo, C hi) { return zino::game::min(zino::game::max(v, lo), hi); }

namespace native {
inline Value call(int id, Value* args, int n) { return script::callNative(id, args, n); }
Object current();
}

/// Anything in your game world.
struct Object {
  uint32_t id = 0;
  Object() = default;
  Object(std::nullptr_t) {}
  explicit Object(uint32_t id) : id(id) {}
  explicit operator bool() const { return id != 0; }
  bool operator==(const Object& b) const { return id == b.id; }
  bool operator!=(const Object& b) const { return id != b.id; }
//@METHODS
};
inline Object native::current() { return Object(script::currentNative()); }
inline string str(const Object& o) { return "Object#" + std::to_string(o.id); }

//@FUNCTIONS
struct Endl {};
inline constexpr Endl endl{};
struct Cout {
  std::string buf;
  template <class T> Cout& operator<<(const T& v) { buf += str(v); return *this; }
  Cout& operator<<(Endl) { print(string(buf)); buf.clear(); return *this; }
};
inline Cout cout;

/// Base of every compiled script.
struct Script {
  Object self = native::current();
  virtual ~Script() = default;
};
}  // namespace zino::game
)HDR";
}  // namespace zino::script
