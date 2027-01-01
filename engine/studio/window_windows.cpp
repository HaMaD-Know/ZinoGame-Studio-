// A window whose whole inside is Microsoft's WebView2, which comes with Windows 11 and with Edge on Windows 10.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <WebView2.h>
#include <iostream>
#include "studio/files.h"
#include "studio/window.h"

namespace zino::studio {

static std::wstring wide(const std::string& s) {
  std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
  return w;
}
void tell(const std::string& problem) {
  std::cerr << problem << std::endl;
  if (!std::getenv("ZINO_QUIET")) MessageBoxW(nullptr, wide(problem).c_str(), L"Zino Studio", MB_OK | MB_ICONERROR);
}
static fs::path known(REFKNOWNFOLDERID id) {
  PWSTR p = nullptr;
  fs::path r = SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &p)) ? fs::path(p) : fs::path(L".");
  CoTaskMemFree(p);
  return r;
}
fs::path documentsFolder() { return known(FOLDERID_Documents); }
fs::path dataFolder() { return known(FOLDERID_LocalAppData) / "Zino Studio"; }

/// WebView2 answers through objects; this makes one from a function.
template <class I, class... A>
struct Answer final : I {
  std::atomic<ULONG> count{1};
  const IID& iid;
  std::function<HRESULT(A...)> f;
  Answer(const IID& i, std::function<HRESULT(A...)> g) : iid(i), f(std::move(g)) {}
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID r, void** o) override {
    if (r == iid || r == IID_IUnknown) { *o = static_cast<I*>(this); AddRef(); return S_OK; }
    *o = nullptr;
    return E_NOINTERFACE;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++count; }
  ULONG STDMETHODCALLTYPE Release() override { ULONG n = --count; if (!n) delete this; return n; }
  HRESULT STDMETHODCALLTYPE Invoke(A... a) override { return f(a...); }
};
/// Hands the object over and lets go of our own share of it.
template <class T> struct Lent { T* p; ~Lent() { p->Release(); } operator T*() const { return p; } };
#define ANSWER(I, ...) Lent<Answer<I, __VA_ARGS__>>{new Answer<I, __VA_ARGS__>(IID_##I,
#define END )}

static constexpr UINT kCall = WM_APP + 1, kLeave = WM_APP + 2;
static constexpr COLORREF kDark = RGB(0x1d, 0x16, 0x22);

class WebWindow : public Window {
 public:
  explicit WebWindow(bool visible) : visible_(visible), main_(GetCurrentThreadId()) {}
  bool dialogs() const override { return true; }

  void run(const std::string& url) override {
    url_ = wide(url);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    HINSTANCE me = GetModuleHandleW(nullptr);
    WNDCLASSEXW c{};
    c.cbSize = sizeof c;
    c.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
      if (m == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
      auto* self = reinterpret_cast<WebWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
      return self ? self->message(h, m, w, l) : DefWindowProcW(h, m, w, l);
    };
    c.hInstance = me;
    c.hIcon = LoadIconW(me, L"ZINO_ICON");
    c.hIconSm = HICON(LoadImageW(me, L"ZINO_ICON", IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    c.hbrBackground = CreateSolidBrush(kDark);
    c.lpszClassName = L"ZinoStudio";
    RegisterClassExW(&c);
    const Json at = settings()["window"];
    const bool known = at.size() == 5;
    window_ = CreateWindowExW(0, c.lpszClassName, L"Zino Studio", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1440, 900, nullptr, nullptr, me, this);
    BOOL on = TRUE;
    DwmSetWindowAttribute(window_, 20, &on, sizeof on);  // a dark title bar, where Windows has one
    if (known) {  // where it was last time; SetWindowPlacement keeps it on a screen that exists
      WINDOWPLACEMENT p{};
      p.length = sizeof p;
      p.rcNormalPosition = {at.at(0).integer(), at.at(1).integer(), at.at(2).integer(), at.at(3).integer()};
      p.showCmd = SW_HIDE;
      SetWindowPlacement(window_, &p);
    }
    if (visible_) {
      ShowWindow(window_, !known || at.at(4).boolean() ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL);  // at once: the page takes a moment
      UpdateWindow(window_);
      if (!begin()) withoutWebView();
    }
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
  }

  fs::path askSave(const std::string& name) override {
    fs::path r;
    call([&] {
      std::wstring file = wide(name), kind = fs::path(file).extension().wstring();
      file.resize(32768);
      std::wstring filter = (kind.empty() ? L"All files" : kind.substr(1) + L" files") + L'\0' + L"*" + (kind.empty() ? L".*" : kind) + L'\0' + L'\0';
      OPENFILENAMEW o{};
      o.lStructSize = sizeof o;
      o.hwndOwner = window_;
      o.lpstrFilter = filter.c_str();
      o.lpstrFile = file.data();
      o.nMaxFile = DWORD(file.size());
      o.lpstrDefExt = kind.empty() ? nullptr : kind.c_str() + 1;
      o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY | OFN_EXPLORER;
      if (GetSaveFileNameW(&o)) r = file.c_str();
    });
    return r;
  }
  fs::path askOpen() override {
    fs::path r;
    call([&] {
      std::wstring file(32768, 0), at = (known(FOLDERID_Documents) / "Zino Games").wstring();
      OPENFILENAMEW o{};
      o.lStructSize = sizeof o;
      o.hwndOwner = window_;
      o.lpstrFilter = L"Zino games\0*.zino;*.zino.json\0All files\0*.*\0";
      o.lpstrFile = file.data();
      o.nMaxFile = DWORD(file.size());
      o.lpstrInitialDir = at.c_str();
      o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY | OFN_EXPLORER;
      if (GetOpenFileNameW(&o)) r = file.c_str();
    });
    return r;
  }
  bool share(Shared& s) override {
    bool ok = false;
    call([&] {
      if (!web_) return;
      if (!buffer_) {
        ICoreWebView2Environment12* e = nullptr;
        if (FAILED(env_->QueryInterface(IID_ICoreWebView2Environment12, reinterpret_cast<void**>(&e)))) return;  // an older WebView2: pictures go the slower way
        const size_t each = 16 << 20;
        BYTE* p = nullptr;
        if (SUCCEEDED(e->CreateSharedBuffer(each * 2, &buffer_)) && SUCCEEDED(buffer_->get_Buffer(&p))) { s.each = each; s.data = p; }
        e->Release();
      }
      ICoreWebView2_17* w = nullptr;
      if (buffer_ && SUCCEEDED(web_->QueryInterface(IID_ICoreWebView2_17, reinterpret_cast<void**>(&w)))) {
        ok = SUCCEEDED(w->PostSharedBufferToScript(buffer_, COREWEBVIEW2_SHARED_BUFFER_ACCESS_READ_ONLY, (L"{\"each\":" + std::to_wstring(s.each) + L"}").c_str()));
        w->Release();
      }
    });
    return ok;
  }
  void leave() override { PostMessageW(window_, kLeave, 0, 0); }
  void pages(int open) override {  // only matters when the page is not in our own window
    open_ = open;
    if (!web_ && open == 0 && window_) PostMessageW(window_, kCall + 9, 0, 0);
  }
  void show(const fs::path& folder) override { ShellExecuteW(nullptr, L"open", fs::path(folder).make_preferred().c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
  bool start(const fs::path& program, const std::vector<std::string>& args, const fs::path& in) override {
    std::wstring line = L"\"" + program.wstring() + L"\"";
    for (auto& s : args) line += L" \"" + wide(s) + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    AllowSetForegroundWindow(ASFW_ANY);
    if (!CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, in.empty() ? nullptr : in.c_str(), &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
  }

 private:
  /// Runs something on the window's thread and waits for it.
  void call(const std::function<void()>& f) {
    if (GetCurrentThreadId() == main_) f();
    else if (window_) SendMessageW(window_, kCall, 0, LPARAM(&f));
  }
  void fit() {
    if (!view_) return;
    RECT r;
    GetClientRect(window_, &r);
    view_->put_Bounds(r);
  }

  static bool worked(const char* what, HRESULT r) {
    if (FAILED(r)) std::cerr << what << " could not start: " << std::hex << unsigned(r) << std::dec << std::endl;
    return SUCCEEDED(r);
  }
  bool begin() {
    if (!loader) return false;
    // Microsoft's own loader has to be a file
    const fs::path file = data / "WebView2Loader.dll";
    const std::string_view want(static_cast<const char*>(loader), loaderSize);
    if (readAll(file) != want) try { writeAll(file, want); } catch (std::exception&) { return false; }
    HMODULE dll = LoadLibraryExW(file.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    using Create = HRESULT(STDAPICALLTYPE*)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
    auto create = dll ? reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(dll, "CreateCoreWebView2EnvironmentWithOptions"))) : nullptr;
    if (!create) return false;
    const std::wstring own = webview.wstring(), folder = (data / "window").wstring();
    return worked("WebView2", create(own.empty() ? nullptr : own.c_str(), folder.c_str(), nullptr, ANSWER(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, HRESULT, ICoreWebView2Environment*) [this](HRESULT r, ICoreWebView2Environment* e) -> HRESULT {
      if (!worked("WebView2's environment", r) || !e) { withoutWebView(); return S_OK; }
      env_ = e;
      e->AddRef();
      const HRESULT asked = e->CreateCoreWebView2Controller(window_, ANSWER(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, HRESULT, ICoreWebView2Controller*) [this](HRESULT r, ICoreWebView2Controller* c) -> HRESULT {
        if (!worked("WebView2's view", r) || !c) { withoutWebView(); return S_OK; }
        view_ = c;
        c->AddRef();
        filled();
        return S_OK;
      } END);
      if (!worked("WebView2's view", asked)) withoutWebView();
      return S_OK;
    } END));
  }
  /// The web view is there: set it up and open the page.
  void filled() {
    view_->get_CoreWebView2(&web_);
    ICoreWebView2Controller2* dark = nullptr;
    if (SUCCEEDED(view_->QueryInterface(IID_ICoreWebView2Controller2, reinterpret_cast<void**>(&dark)))) { dark->put_DefaultBackgroundColor({255, GetRValue(kDark), GetGValue(kDark), GetBValue(kDark)}); dark->Release(); }
    ICoreWebView2Settings* s = nullptr;
    if (SUCCEEDED(web_->get_Settings(&s))) {
      s->put_AreDefaultContextMenusEnabled(FALSE);
      s->put_IsStatusBarEnabled(FALSE);
      s->put_IsZoomControlEnabled(FALSE);
      s->put_AreDevToolsEnabled(FALSE);
      s->put_IsBuiltInErrorPageEnabled(FALSE);
      ICoreWebView2Settings3* k = nullptr;
      if (SUCCEEDED(s->QueryInterface(IID_ICoreWebView2Settings3, reinterpret_cast<void**>(&k)))) { k->put_AreBrowserAcceleratorKeysEnabled(FALSE); k->Release(); }  // Ctrl+F and friends belong to the editor
      s->Release();
    }
    EventRegistrationToken t;
    web_->add_DocumentTitleChanged(ANSWER(ICoreWebView2DocumentTitleChangedEventHandler, ICoreWebView2*, IUnknown*) [this](ICoreWebView2* w, IUnknown*) -> HRESULT {
      LPWSTR s = nullptr;
      if (SUCCEEDED(w->get_DocumentTitle(&s))) { SetWindowTextW(window_, s); CoTaskMemFree(s); }
      return S_OK;
    } END, &t);
    web_->add_ContainsFullScreenElementChanged(ANSWER(ICoreWebView2ContainsFullScreenElementChangedEventHandler, ICoreWebView2*, IUnknown*) [this](ICoreWebView2* w, IUnknown*) -> HRESULT {
      BOOL on = FALSE;
      w->get_ContainsFullScreenElement(&on);
      whole(on);
      return S_OK;
    } END, &t);
    web_->add_NavigationStarting(ANSWER(ICoreWebView2NavigationStartingEventHandler, ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs*) [this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT {
      LPWSTR u = nullptr;
      a->get_Uri(&u);
      if (u && wcsncmp(u, url_.c_str(), url_.size())) { a->put_Cancel(TRUE); outside(u); }
      CoTaskMemFree(u);
      return S_OK;
    } END, &t);
    web_->add_NewWindowRequested(ANSWER(ICoreWebView2NewWindowRequestedEventHandler, ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs*) [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* a) -> HRESULT {
      LPWSTR u = nullptr;
      a->get_Uri(&u);
      a->put_Handled(TRUE);
      if (u) outside(u);
      CoTaskMemFree(u);
      return S_OK;
    } END, &t);
    web_->add_ProcessFailed(ANSWER(ICoreWebView2ProcessFailedEventHandler, ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs*) [this](ICoreWebView2* w, ICoreWebView2ProcessFailedEventArgs* a) -> HRESULT {
      COREWEBVIEW2_PROCESS_FAILED_KIND k;
      a->get_ProcessFailedKind(&k);
      if (k == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED) w->Reload();
      if (k == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED) { tell("The Studio's window stopped working. Your game is saved; please start Zino Studio again."); DestroyWindow(window_); }
      return S_OK;
    } END, &t);
    fit();
    web_->Navigate(url_.c_str());
    view_->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
  }
  /// Links that lead out of the Studio open in the person's own browser.
  static void outside(const wchar_t* u) { if (!wcsncmp(u, L"https://", 8) || !wcsncmp(u, L"http://", 7)) ShellExecuteW(nullptr, L"open", u, nullptr, nullptr, SW_SHOWNORMAL); }
  /// Very old or stripped-down Windows: Edge itself shows the page, without tabs; or any other browser.
  void withoutWebView() {
    ShowWindow(window_, SW_HIDE);
    const std::wstring args = L"--app=" + url_ + L" --start-maximized --user-data-dir=\"" + (data / "window-edge").wstring() + L"\"";
    if (INT_PTR(ShellExecuteW(nullptr, L"open", L"msedge.exe", args.c_str(), nullptr, SW_SHOWNORMAL)) > 32) return;
    if (INT_PTR(ShellExecuteW(nullptr, L"open", url_.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32) return;
    tell("Zino Studio needs Microsoft Edge WebView2 for its window. It is free: search for \"WebView2 Runtime\" on microsoft.com.");
    PostQuitMessage(1);
  }
  void whole(bool on) {  // the whole screen and back
    static WINDOWPLACEMENT before{sizeof(WINDOWPLACEMENT), 0, 0, {}, {}, {}};
    const LONG_PTR style = GetWindowLongPtrW(window_, GWL_STYLE);
    if (on && style & WS_OVERLAPPEDWINDOW) {
      MONITORINFO m{};
      m.cbSize = sizeof m;
      GetWindowPlacement(window_, &before);
      GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &m);
      SetWindowLongPtrW(window_, GWL_STYLE, style & ~LONG_PTR(WS_OVERLAPPEDWINDOW));
      const RECT& r = m.rcMonitor;
      SetWindowPos(window_, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else if (!on && !(style & WS_CAPTION)) {
      SetWindowLongPtrW(window_, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
      SetWindowPlacement(window_, &before);
      SetWindowPos(window_, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
  }
  void remember() {
    WINDOWPLACEMENT p{};
    p.length = sizeof p;
    if (!web_ || !GetWindowPlacement(window_, &p)) return;
    Json j = Json::object(), a = Json::array();
    for (LONG v : {p.rcNormalPosition.left, p.rcNormalPosition.top, p.rcNormalPosition.right, p.rcNormalPosition.bottom}) a.push(int(v));
    a.push(p.showCmd == SW_SHOWMAXIMIZED || (p.showCmd == SW_SHOWMINIMIZED && p.flags & WPF_RESTORETOMAXIMIZED));
    j.set("window", a);
    try { keep(j); } catch (std::exception&) {}
  }

  LRESULT message(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
      case kCall: (*reinterpret_cast<const std::function<void()>*>(l))(); return 0;
      case kCall + 9: SetTimer(h, 2, 5000, nullptr); return 0;
      case WM_SIZE: fit(); return 0;
      case WM_MOVE: if (view_) view_->NotifyParentWindowPositionChanged(); return 0;
      case WM_SETFOCUS: if (view_) view_->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC); return 0;
      case WM_GETMINMAXINFO: reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {720, 480}; return 0;
      case WM_DPICHANGED: {
        const RECT& r = *reinterpret_cast<RECT*>(l);
        SetWindowPos(h, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
      }
      case WM_QUERYENDSESSION: if (web_) web_->ExecuteScript(L"window.zinoLeave&&zinoLeave()", nullptr); return TRUE;
      case WM_CLOSE:  // the page saves first, then says it may go
        if (!web_ || leaving_) break;
        leaving_ = true;
        remember();
        web_->ExecuteScript(L"window.zinoLeave?zinoLeave():0", nullptr);
        SetTimer(h, 1, 6000, nullptr);
        return 0;
      case kLeave: DestroyWindow(h); return 0;
      case WM_TIMER:
        KillTimer(h, w);
        if (w == 1 || open_ == 0) DestroyWindow(h);
        return 0;
      case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
  }

  const bool visible_;
  const DWORD main_;
  HWND window_ = nullptr;
  std::wstring url_;
  ICoreWebView2Environment* env_ = nullptr;
  ICoreWebView2Controller* view_ = nullptr;
  ICoreWebView2* web_ = nullptr;
  ICoreWebView2SharedBuffer* buffer_ = nullptr;
  std::atomic<int> open_{0};
  bool leaving_ = false;
};
std::unique_ptr<Window> makeWindow(bool visible) { return std::make_unique<WebWindow>(visible); }
}  // namespace zino::studio
