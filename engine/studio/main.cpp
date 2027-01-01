// Zino Studio for PC. One program: the engine in C++, the editor's pages behind it, and a window.
//   zino_studio [game.zino]     for development and tests: [--pages studio/dist] [--no-window] [--games DIR] [--data DIR]
//                               [--save-to DIR] instead of a dialog, [--webview DIR] another WebView2, [--play-game FILE] the player
#include <cstdio>
#include <cstring>
#include <iostream>
#include "platform/args.h"
#include "studio/engine.h"
#include "studio/files.h"
#include "studio/window.h"
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

int zinoPlayerMain(int argc, char** argv);

using namespace zino;
using namespace zino::studio;

static const char* typeOf(const std::string& path) {
  static const std::map<std::string, const char*> t = {{"html", "text/html;charset=utf-8"}, {"js", "text/javascript"}, {"css", "text/css"}, {"wasm", "application/wasm"}, {"svg", "image/svg+xml"},
    {"jpg", "image/jpeg"}, {"png", "image/png"}, {"gif", "image/gif"}, {"ttf", "font/ttf"}, {"woff2", "font/woff2"}, {"json", "application/json"}, {"mp3", "audio/mpeg"}, {"ogg", "audio/ogg"}, {"wav", "audio/wav"}, {"cur", "image/x-icon"}};
  auto i = t.find(path.substr(path.rfind('.') + 1));
  return i == t.end() ? "application/octet-stream" : i->second;
}

int main(int argc, char** argv) {
#ifdef _WIN32
  // arguments as UTF-8, whatever the system's language
  static std::vector<std::string> text;
  static std::vector<char*> list;
  if (int n = 0; wchar_t** w = CommandLineToArgvW(GetCommandLineW(), &n)) {
    for (int i = 0; i < n; i++) text.push_back(utf8(fs::path(w[i])));
    for (auto& s : text) list.push_back(s.data());
    list.push_back(nullptr);
    argc = n;
    argv = list.data();
    LocalFree(w);
  }
#endif
  if (argc > 2 && !strcmp(argv[1], "--play-game")) return zinoPlayerMain(argc - 1, argv + 1);  // "--play-game" takes the place of the program's name
  Args a(argc, argv);
  try {
    Files files(a.has("--games") ? fromUtf8(a.get("--games", "")) : documentsFolder() / "Zino Games", a.has("--data") ? fromUtf8(a.get("--data", "")) : dataFolder());
    Pages pages;
    if (!pages.open(a.get("--pages", ""))) { tell("This copy of Zino Studio is incomplete. Please download it again."); return 1; }
    auto window = makeWindow(!a.has("--no-window"));
    window->data = files.data;
    window->webview = fromUtf8(a.get("--webview", ""));
    window->settings = [&] { return files.settings(); };
    window->keep = [&](const Json& j) { files.set(j); };
    Pages::Page dll;
    if (pages.get("WebView2Loader.dll", dll)) { window->loader = dll.data.data(); window->loaderSize = dll.data.size(); }

    Engine engine;
    const std::string problem = engine.start(files.settings()["quality"].integer(1));
    if (!problem.empty()) std::cerr << problem << "\n";
    std::string first, unopened;
    if (!a.file.empty()) try { first = files.open(fromUtf8(a.file)); } catch (std::exception& e) { unopened = e.what(); }
    const fs::path saveTo = fromUtf8(a.get("--save-to", ""));

    Server server;
    server.staying = [&](int n) { window->pages(n); };
    server.answer = [&](Request& q) -> Reply {
      Reply r;
      const std::string& p = q.path;
      if (p == "do") return engine.work(q);
      if (p == "alive") { r.stay = true; r.type = "text/event-stream"; return r; }
      if (p.rfind("pc/", 0) == 0) {
        const std::string what = p.substr(3);
        Json j = Json::object();
        if (q.method != "POST") { r.status = 405; return r; }
        if (what == "list") j = files.list();
        else if (what == "load") { r.data = files.load(q.arg("id")); return r; }
        else if (what == "save") j.set("file", utf8(files.save(q.arg("id"), q.arg("name"), q.body)));
        else if (what == "picture") files.picture(q.arg("id"), q.body);
        else if (what == "delete") files.remove(q.arg("id"));
        else if (what == "set") files.set(Json::parse(q.body));
        else if (what == "open") { auto f = window->askOpen(); j.set("id", f.empty() ? "" : files.open(f)); }
        else if (what == "export") {
          fs::path to = saveTo.empty() ? window->askSave(safeName(q.arg("name"))) : saveTo / fromUtf8(safeName(q.arg("name")));
          if (!to.empty()) writeAll(to, q.body);
          j.set("file", to.empty() ? "" : utf8(to));
        } else if (what == "run") {
          const fs::path dir = files.data / "run";
          writeAll(dir / "game.zino", q.body);
          if (!window->start(thisProgram(), {"--play-game", "game.zino", "--quality", std::to_string(files.settings()["quality"].integer(1))}, dir)) throw std::runtime_error("The game's window could not be opened");
        } else if (what == "share") j.set("ok", window->share(engine.shared));
        else if (what == "folder") window->show(files.games);
        else if (what == "leave") window->leave();
        else r.status = 404;
        r.data = j.dump();
        return r;
      }
      if (p.rfind("picture/", 0) == 0) { r.type = "image/jpeg"; r.data = files.picture(p.substr(8)); if (r.data.empty()) r.status = 404; return r; }
      Pages::Page page;
      const std::string name = p.empty() ? "index.html" : p;
      if (name == "WebView2Loader.dll" || !pages.get(name, page)) { r.status = 404; return r; }
      r.type = typeOf(name);
      if (name == "index.html") {  // what the page should know from its first line on
        r.data = std::string(page.data);
        Json info = Json::object();
        info.set("engine", problem.empty());
        info.set("problem", problem);
        info.set("renderer", engine.renderer);
        info.set("dialogs", window->dialogs() || !saveTo.empty());
        info.set("settings", files.settings());
        info.set("open", first);
        info.set("notice", unopened);
        info.set("games", utf8(files.games));
        std::string js = info.dump();
        for (size_t i = 0; (i = js.find('<', i)) != std::string::npos;) js.replace(i, 1, "\\u003c");
        const std::string mark = "<script src=\"engine/zino.js\"></script>";
        size_t i = r.data.find(mark);
        if (i != std::string::npos) r.data.replace(i, mark.size(), "<script>window.zinoPC=" + js + "</script>" + (problem.empty() ? "" : mark));
        return r;
      }
      if (page.own.empty()) r.view = page.data; else r.data = std::move(page.own);
      r.gzip = page.gzip;
      return r;
    };
    const std::string url = server.start();
    if (url.empty()) { tell("Zino Studio can't talk to its own window. A firewall may be blocking local connections."); return 1; }
    std::cout << url << std::endl;
    window->run(url);
    std::fflush(nullptr);
    std::_Exit(0);  // connections may still be open; everything is on disk
  } catch (std::exception& e) {
    tell(e.what());
    return 1;
  }
}
