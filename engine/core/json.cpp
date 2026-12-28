#include "core/json.h"
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace zino {

const Json& Json::operator[](std::string_view k) const {
  static const Json nil;
  for (auto& f : o_) if (f.first == k) return f.second;
  return nil;
}
Json& Json::set(std::string_view k, Json v) {
  t_ = Object;
  for (auto& f : o_) if (f.first == k) { f.second = std::move(v); return *this; }
  o_.emplace_back(std::string(k), std::move(v));
  return *this;
}

namespace {
struct Parser {
  std::string_view s;
  size_t i = 0;
  int depth = 0;
  [[noreturn]] void fail(const char* m) { throw std::runtime_error(std::string("JSON error at ") + std::to_string(i) + ": " + m); }
  void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) i++; }
  char peek() { ws(); return i < s.size() ? s[i] : '\0'; }
  void expect(char c) { if (peek() != c) fail("unexpected character"); i++; }
  bool lit(const char* w) { size_t n = strlen(w); if (s.substr(i, n) == w) { i += n; return true; } return false; }
  unsigned hex4() {
    if (i + 4 > s.size()) fail("bad \\u escape");
    unsigned v = 0;
    for (int k = 0; k < 4; k++) {
      char c = s[i++];
      v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : (fail("bad \\u escape"), 0));
    }
    return v;
  }
  std::string string() {
    expect('"');
    std::string o;
    for (;;) {
      if (i >= s.size()) fail("unterminated string");
      char c = s[i++];
      if (c == '"') return o;
      if (c != '\\') { o += c; continue; }
      if (i >= s.size()) fail("unterminated string");
      c = s[i++];
      switch (c) {
        case 'n': o += '\n'; break;
        case 't': o += '\t'; break;
        case 'r': o += '\r'; break;
        case 'b': o += '\b'; break;
        case 'f': o += '\f'; break;
        case 'u': {
          unsigned u = hex4();
          if (u >= 0xD800 && u < 0xDC00 && s.substr(i, 2) == "\\u") { i += 2; u = 0x10000 + ((u - 0xD800) << 10) + (hex4() - 0xDC00); }
          if (u < 0x80) o += char(u);
          else if (u < 0x800) { o += char(0xC0 | u >> 6); o += char(0x80 | (u & 63)); }
          else if (u < 0x10000) { o += char(0xE0 | u >> 12); o += char(0x80 | (u >> 6 & 63)); o += char(0x80 | (u & 63)); }
          else { o += char(0xF0 | u >> 18); o += char(0x80 | (u >> 12 & 63)); o += char(0x80 | (u >> 6 & 63)); o += char(0x80 | (u & 63)); }
          break;
        }
        default: o += c;
      }
    }
  }
  Json value() {
    if (++depth > 200) fail("too deeply nested");
    Json r;
    char c = peek();
    if (c == '{') {
      i++;
      r = Json::object();
      if (peek() == '}') i++;
      else for (;;) {
        ws();
        std::string k = string();
        expect(':');
        r.set(k, value());
        if (peek() == ',') { i++; continue; }
        expect('}');
        break;
      }
    } else if (c == '[') {
      i++;
      r = Json::array();
      if (peek() == ']') i++;
      else for (;;) {
        r.push(value());
        if (peek() == ',') { i++; continue; }
        expect(']');
        break;
      }
    } else if (c == '"') r = Json(string());
    else if (lit("true")) r = Json(true);
    else if (lit("false")) r = Json(false);
    else if (lit("null")) r = Json();
    else {
      size_t b = i;
      while (i < s.size() && (isdigit((unsigned char)s[i]) || strchr("+-.eE", s[i]))) i++;
      if (b == i) fail("unexpected character");
      std::string n(s.substr(b, i - b));
      char* end;
      double d = strtod(n.c_str(), &end);
      if (*end) fail("bad number");
      r = Json(d);
    }
    depth--;
    return r;
  }
};
void quote(std::string& o, const std::string& s) {
  o += '"';
  for (unsigned char c : s) {
    if (c == '"') o += "\\\"";
    else if (c == '\\') o += "\\\\";
    else if (c == '\n') o += "\\n";
    else if (c == '\t') o += "\\t";
    else if (c == '\r') o += "\\r";
    else if (c < 32) { char b[8]; snprintf(b, 8, "\\u%04x", c); o += b; }
    else o += char(c);
  }
  o += '"';
}
}  // namespace

Json Json::parse(std::string_view text) {
  Parser p{text};
  Json j = p.value();
  p.ws();
  if (p.i != text.size()) p.fail("trailing characters");
  return j;
}
void Json::write(std::string& o) const {
  switch (t_) {
    case Null: o += "null"; break;
    case Bool: o += n_ ? "true" : "false"; break;
    case Number: {
      if (!std::isfinite(n_)) { o += "0"; break; }
      char b[32];
      if (n_ == std::floor(n_) && std::fabs(n_) < 1e15) snprintf(b, 32, "%lld", (long long)n_);
      else snprintf(b, 32, "%.7g", n_);
      o += b;
      break;
    }
    case String: quote(o, s_); break;
    case Array: {
      o += '[';
      for (size_t i = 0; i < a_.size(); i++) { if (i) o += ','; a_[i].write(o); }
      o += ']';
      break;
    }
    case Object: {
      o += '{';
      for (size_t i = 0; i < o_.size(); i++) { if (i) o += ','; quote(o, o_[i].first); o += ':'; o_[i].second.write(o); }
      o += '}';
      break;
    }
  }
}
std::string Json::dump() const { std::string o; write(o); return o; }

std::vector<uint8_t> base64Decode(std::string_view s) {
  std::vector<uint8_t> out;
  out.reserve(s.size() * 3 / 4);
  uint32_t acc = 0;
  int bits = 0;
  for (char c : s) {
    int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
    if (v < 0) continue;
    acc = acc << 6 | uint32_t(v);
    if ((bits += 6) >= 8) { bits -= 8; out.push_back(uint8_t(acc >> bits)); }
  }
  return out;
}
}  // namespace zino
