// Zino Engine - small JSON value, parser and writer.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "core/math.h"

namespace zino {

class Json {
 public:
  enum Type { Null, Bool, Number, String, Array, Object };
  using Obj = std::vector<std::pair<std::string, Json>>;  // keeps key order

  Json() = default;
  Json(bool b) : t_(Bool), n_(b) {}
  Json(double n) : t_(Number), n_(n) {}
  Json(float n) : t_(Number), n_(n) {}
  Json(int n) : t_(Number), n_(n) {}
  Json(const char* s) : t_(String), s_(s) {}
  Json(std::string s) : t_(String), s_(std::move(s)) {}
  Json(Vec3 v) : t_(Array), a_{Json(v.x), Json(v.y), Json(v.z)} {}
  static Json array() { Json j; j.t_ = Array; return j; }
  static Json object() { Json j; j.t_ = Object; return j; }

  /// Throws std::runtime_error with a position on malformed input.
  static Json parse(std::string_view text);
  std::string dump() const;

  Type type() const { return t_; }
  bool isNull() const { return t_ == Null; }
  bool isObject() const { return t_ == Object; }
  bool isArray() const { return t_ == Array; }
  bool isString() const { return t_ == String; }
  bool isNumber() const { return t_ == Number; }

  bool boolean(bool d = false) const { return t_ == Bool || t_ == Number ? n_ != 0 : d; }
  float num(float d = 0) const { return t_ == Number || t_ == Bool ? float(n_) : d; }
  int integer(int d = 0) const { return t_ == Number ? int(n_) : d; }
  const std::string& str() const { return s_; }
  std::string str(const char* d) const { return t_ == String ? s_ : d; }
  Vec3 vec3(Vec3 d = {}) const { return t_ == Array && a_.size() >= 3 ? Vec3(a_[0].num(), a_[1].num(), a_[2].num()) : d; }

  const std::vector<Json>& items() const { return a_; }
  const Obj& fields() const { return o_; }
  size_t size() const { return t_ == Array ? a_.size() : o_.size(); }
  bool has(std::string_view k) const { return !(*this)[k].isNull(); }
  const Json& operator[](std::string_view k) const;
  const Json& operator[](const char* k) const { return (*this)[std::string_view(k)]; }
  const Json& at(size_t i) const { static const Json nil; return i < a_.size() ? a_[i] : nil; }
  Json& set(std::string_view k, Json v);
  void push(Json v) { t_ = Array; a_.push_back(std::move(v)); }

 private:
  void write(std::string& out) const;
  Type t_ = Null;
  double n_ = 0;
  std::string s_;
  std::vector<Json> a_;
  Obj o_;
};

std::vector<uint8_t> base64Decode(std::string_view s);

}  // namespace zino
