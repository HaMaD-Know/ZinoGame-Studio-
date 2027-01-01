#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif
#include "studio/files.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include "studio/server.h"

namespace zino::studio {

std::string utf8(const fs::path& p) { auto s = p.generic_u8string(); return {s.begin(), s.end()}; }
fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())).make_preferred(); }
std::string readAll(const fs::path& p) {
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  if (!f) return "";
  std::string s(size_t(std::max<std::streamoff>(0, f.tellg())), 0);
  f.seekg(0);
  f.read(s.data(), std::streamsize(s.size()));
  return s;
}
void writeAll(const fs::path& p, std::string_view data) {
  std::error_code e;
  fs::create_directories(p.parent_path(), e);
  fs::path part = p;
  part += ".part";
  {
    std::ofstream f(part, std::ios::binary);
    f.write(data.data(), std::streamsize(data.size()));
    f.close();
    if (!f) { fs::remove(part, e); throw std::runtime_error("The file " + utf8(p) + " can't be written. Is the disk full or the folder protected?"); }
  }
  fs::rename(part, p, e);
  if (e) { std::error_code no; fs::remove(part, no); throw std::runtime_error("The file " + utf8(p) + " can't be written: " + e.message()); }
}
std::string safeName(const std::string& s) {
  std::string o;
  for (char c : s) if (uint8_t(c) >= 32 && !strchr("<>:\"/\\|?*", c)) o += c;
  if (o.size() > 120) { o.resize(120); while (!o.empty() && (o.back() & 0xC0) == 0x80) o.pop_back(); if (!o.empty() && (o.back() & 0x80)) o.pop_back(); }
  while (!o.empty() && (o.back() == '.' || o.back() == ' ')) o.pop_back();
  while (!o.empty() && (o[0] == ' ' || o[0] == '.')) o.erase(0, 1);
  std::string up = o.substr(0, o.find('.'));
  std::transform(up.begin(), up.end(), up.begin(), [](char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; });
  for (const char* k : {"CON", "PRN", "AUX", "NUL"}) if (up == k) return "_" + o;  // Windows keeps these names for devices
  if (up.size() == 4 && (up.rfind("COM", 0) == 0 || up.rfind("LPT", 0) == 0) && up[3] >= '0' && up[3] <= '9') return "_" + o;
  return o.empty() ? "Game" : o;
}
static bool goodId(const std::string& id) { return !id.empty() && id.size() < 64 && std::all_of(id.begin(), id.end(), [](char c) { return isalnum(uint8_t(c)) || c == '-' || c == '_'; }); }

Files::Files(fs::path g, fs::path d) : games(std::move(g)), data(std::move(d)) {
  std::error_code e;
  fs::create_directories(games, e);
  fs::create_directories(data / "pictures", e);
  auto parsed = [](const fs::path& p) { try { return Json::parse(readAll(p)); } catch (std::exception&) { return Json(); } };
  if (Json j = parsed(data / "settings.json"); j.isObject()) settings_ = j;
  const Json known = parsed(data / "games.json");
  for (auto& j : known.items()) if (goodId(j["id"].str())) all_.push_back({j["id"].str(), fromUtf8(j["file"].str())});
  // the newest 40 backups stay
  std::vector<fs::directory_entry> old;
  for (auto& f : fs::directory_iterator(data / "backups", e)) old.push_back(f);
  std::sort(old.begin(), old.end(), [](auto& a, auto& b) { std::error_code n; return a.last_write_time(n) > b.last_write_time(n); });
  for (size_t i = 40; i < old.size(); i++) fs::remove(old[i], e);
}
void Files::store() {
  Json a = Json::array();
  for (auto& g : all_) { Json j = Json::object(); j.set("id", g.id); j.set("file", utf8(g.file)); a.push(j); }
  writeAll(data / "games.json", a.dump());
}
Files::Game* Files::find(const std::string& id) { for (auto& g : all_) if (g.id == id) return &g; return nullptr; }
bool Files::inside(const fs::path& p) const { std::error_code e; return fs::equivalent(p.parent_path(), games, e); }
/// The list follows the disk: files that were copied in or removed with the file manager count too.
void Files::scan() {
  std::error_code e;
  size_t was = all_.size();
  std::erase_if(all_, [](const Game& g) { std::error_code n; return !fs::exists(g.file, n); });
  bool changed = all_.size() != was;
  for (auto& f : fs::directory_iterator(games, e)) {
    if (f.path().extension() != ".zino") continue;
    if (std::none_of(all_.begin(), all_.end(), [&](const Game& g) { std::error_code n; return fs::equivalent(g.file, f.path(), n); })) { all_.push_back({randomHex(8), f.path()}); changed = true; }
  }
  if (changed) store();
}
Json Files::list() {
  std::lock_guard g(m_);
  scan();
  Json a = Json::array();
  for (auto& k : all_) {
    std::error_code e;
    Json j = Json::object();
    auto time = fs::last_write_time(k.file, e);
    auto ago = std::chrono::duration<double, std::milli>(fs::file_time_type::clock::now() - time).count();
    double now = std::chrono::duration<double, std::milli>(std::chrono::system_clock::now().time_since_epoch()).count();
    j.set("id", k.id);
    j.set("name", utf8(k.file.stem()));
    j.set("updated", e ? 0.0 : double(int64_t(now - ago)));
    j.set("file", utf8(k.file));
    j.set("outside", !inside(k.file));
    auto pic = data / "pictures" / (k.id + ".jpg");
    if (fs::exists(pic, e)) j.set("thumb", "picture/" + k.id + "?" + std::to_string(fs::last_write_time(pic, e).time_since_epoch().count() & 0xffffffffff));
    a.push(j);
  }
  return a;
}
std::string Files::load(const std::string& id) {
  std::lock_guard g(m_);
  Game* k = find(id);
  std::string s = k ? readAll(k->file) : "";
  if (s.empty()) throw std::runtime_error("The file of this game is gone or can't be read");
  return s;
}
fs::path Files::unique(const std::string& name, const fs::path& now) const {
  std::error_code e;
  for (int i = 1;; i++) {
    fs::path p = games / fromUtf8(name + (i > 1 ? " " + std::to_string(i) : "") + ".zino");
    if (p == now || !fs::exists(p, e)) return p;
  }
}
fs::path Files::save(const std::string& id, const std::string& name, std::string_view project) {
  if (!goodId(id) || project.empty()) throw std::runtime_error("This game can't be saved");
  std::lock_guard g(m_);
  Game* k = find(id);
  const std::string want = safeName(name);
  if (!k) {
    all_.push_back({id, unique(want, {})});
    k = &all_.back();
    kept_.insert(id);
    writeAll(k->file, project);
    store();
    return k->file;
  }
  std::error_code e;
  if (kept_.insert(id).second && fs::exists(k->file, e)) {  // how it was before this session
    char when[32];
    std::time_t t = std::time(nullptr);
    std::strftime(when, sizeof when, " %Y-%m-%d %H-%M-%S.zino", std::localtime(&t));
    fs::create_directories(data / "backups", e);
    fs::copy_file(k->file, data / "backups" / fromUtf8(utf8(k->file.stem()) + when), fs::copy_options::overwrite_existing, e);
  }
  writeAll(k->file, project);
  std::string stem = utf8(k->file.stem()), plain = stem;
  while (!plain.empty() && isdigit(uint8_t(plain.back()))) plain.pop_back();
  if (stem != want && plain != want + " " && inside(k->file)) {
    fs::path to = unique(want, k->file);
    fs::rename(k->file, to, e);
    if (!e) { k->file = to; store(); }
  }
  return k->file;
}
void Files::picture(const std::string& id, std::string_view jpeg) { if (goodId(id) && jpeg.size() > 3 && uint8_t(jpeg[0]) == 0xFF) writeAll(data / "pictures" / (id + ".jpg"), jpeg); }
std::string Files::picture(const std::string& id) { return goodId(id) ? readAll(data / "pictures" / (id + ".jpg")) : ""; }
void Files::remove(const std::string& id) {
  std::lock_guard g(m_);
  Game* k = find(id);
  if (!k) return;
  std::error_code e;
  if (inside(k->file)) {  // files elsewhere only leave the list
#ifdef _WIN32
    std::wstring from = fs::path(k->file).make_preferred().wstring() + L'\0';
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    if (SHFileOperationW(&op) != 0) throw std::runtime_error("The file can't be moved to the Recycle Bin. Is it open in another program?");
#else
    fs::create_directories(data / "deleted", e);
    fs::rename(k->file, data / "deleted" / (id + " " + k->file.filename().string()), e);
    if (e) throw std::runtime_error("The file can't be removed: " + e.message());
#endif
  }
  fs::remove(data / "pictures" / (id + ".jpg"), e);
  std::erase_if(all_, [&](const Game& x) { return x.id == id; });
  store();
}
std::string Files::open(const fs::path& file) {
  std::error_code e;
  const fs::path p = fs::absolute(file, e);
  if (!fs::is_regular_file(p, e)) throw std::runtime_error("The file " + utf8(file) + " can't be opened");
  std::lock_guard g(m_);
  for (auto& k : all_) if (fs::equivalent(k.file, p, e)) return k.id;
  all_.push_back({randomHex(8), p});
  store();
  return all_.back().id;
}
Json Files::settings() { std::lock_guard g(m_); return settings_; }
void Files::set(const Json& values) {
  std::lock_guard g(m_);
  for (auto& [k, v] : values.fields()) settings_.set(k, v);
  writeAll(data / "settings.json", settings_.dump());
}

fs::path thisProgram() {
#ifdef _WIN32
  std::wstring me(32768, 0);
  me.resize(GetModuleFileNameW(nullptr, me.data(), DWORD(me.size())));
  return me;
#else
  std::error_code e;
  return fs::read_symlink("/proc/self/exe", e);
#endif
}
bool Pages::open(const std::string& folder) {
  folder_ = folder;
  if (!folder_.empty()) return true;
  std::ifstream f(thisProgram(), std::ios::binary | std::ios::ate);
  if (!f) return false;
  // pages one after another, a list of them, "ZINOPACK", and the lengths of the list and of everything. A signature may follow.
  const int64_t all = f.tellg(), look = std::min<int64_t>(all, 65536);
  std::string end(size_t(look), 0);
  f.seekg(all - look);
  f.read(end.data(), look);
  size_t at = end.rfind(std::string("ZINO") + "PACK");
  if (at == std::string::npos || at + 24 > end.size()) return false;
  auto number = [&](size_t o) { uint64_t n = 0; for (int i = 0; i < 8; i++) n |= uint64_t(uint8_t(end[o + size_t(i)])) << (8 * i); return n; };
  const uint64_t list = number(at + 8), total = number(at + 16);
  const int64_t stop = all - look + int64_t(at);
  if (total > uint64_t(stop) || list > total) return false;
  pack_.resize(total);
  f.seekg(stop - int64_t(total));
  f.read(pack_.data(), std::streamsize(total));
  size_t o = 0;
  const Json names = Json::parse(std::string_view(pack_).substr(total - list));
  for (auto& j : names.items()) { size_t n = size_t(j.at(1).integer()); index_[j.at(0).str()] = {o, n, j.at(2).boolean()}; o += n; }
  return bool(f);
}
bool Pages::get(const std::string& path, Page& out) const {
  if (!folder_.empty()) {
    if (path.find("..") != std::string::npos) return false;
    out.own = readAll(fromUtf8(folder_) / fromUtf8(path));
    out.data = out.own;
    return !out.own.empty();
  }
  auto i = index_.find(path);
  if (i == index_.end()) return false;
  out.data = std::string_view(pack_).substr(i->second.at, i->second.size);
  out.gzip = i->second.gzip;
  return true;
}
}  // namespace zino::studio
