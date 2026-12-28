import SwiftUI
import UIKit
import WebKit

/// Shows the game full screen. All files come from the app itself, nothing is loaded from the internet.
@main
struct GameApp: App {
    var body: some Scene {
        WindowGroup {
            GameView()
                .ignoresSafeArea()
                .statusBarHidden()
                .persistentSystemOverlays(.hidden)
                .defersSystemGestures(on: .all)
                .onAppear { UIApplication.shared.isIdleTimerDisabled = true }
        }
    }
}

struct GameView: UIViewRepresentable {
    func makeCoordinator() -> Bridge { Bridge() }

    func makeUIView(context: Context) -> WKWebView {
        let config = WKWebViewConfiguration()
        config.setURLSchemeHandler(GameFiles(), forURLScheme: "zino")
        config.mediaTypesRequiringUserActionForPlayback = []
        config.allowsInlineMediaPlayback = true
        config.userContentController.add(context.coordinator, name: "zino")
        config.userContentController.addUserScript(WKUserScript(source: context.coordinator.script, injectionTime: .atDocumentStart, forMainFrameOnly: true))
        let web = WKWebView(frame: .zero, configuration: config)
        context.coordinator.web = web
        web.isOpaque = false
        web.backgroundColor = UIColor(red: %RED%, green: %GREEN%, blue: %BLUE%, alpha: 1)
        web.scrollView.isScrollEnabled = false
        web.scrollView.contentInsetAdjustmentBehavior = .never
        web.navigationDelegate = context.coordinator
        web.load(URLRequest(url: URL(string: "zino://game/index.html")!))
        return web
    }

    func updateUIView(_ web: WKWebView, context: Context) {}
}

/// Answers the page's requests with files from the "game" folder.
final class GameFiles: NSObject, WKURLSchemeHandler {
    private let types = ["html": "text/html", "js": "text/javascript", "css": "text/css", "json": "application/json", "wasm": "application/wasm",
                         "svg": "image/svg+xml", "png": "image/png", "jpg": "image/jpeg", "ttf": "font/ttf", "gif": "image/gif"]

    func webView(_ web: WKWebView, start task: WKURLSchemeTask) {
        guard let url = task.request.url, let root = Bundle.main.resourceURL?.appendingPathComponent("game", isDirectory: true) else { return }
        let path = url.path.isEmpty || url.path == "/" ? "index.html" : String(url.path.dropFirst())
        let data = path.contains("..") ? nil : try? Data(contentsOf: root.appendingPathComponent(path))
        let type = types[url.pathExtension.lowercased()] ?? "application/octet-stream"
        let head = ["Content-Type": type, "Content-Length": String(data?.count ?? 0), "Cache-Control": "no-cache"]
        task.didReceive(HTTPURLResponse(url: url, statusCode: data == nil ? 404 : 200, httpVersion: "HTTP/1.1", headerFields: head)!)
        task.didReceive(data ?? Data())
        task.didFinish()
    }

    func webView(_ web: WKWebView, stop task: WKURLSchemeTask) {}
}

/// What the page can call as window.zinoApp: keeping saved values, and handing a file to the person playing.
final class Bridge: NSObject, WKScriptMessageHandler, WKNavigationDelegate {
    weak var web: WKWebView?
    private let store = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("saves.json")

    var script: String {
        let kept = (try? Data(contentsOf: store))?.base64EncodedString() ?? "e30="
        return """
        window.zinoApp = {
          kept: () => new TextDecoder().decode(Uint8Array.from(atob('\(kept)'), (c) => c.charCodeAt(0))),
          keep: (json) => window.webkit.messageHandlers.zino.postMessage({ keep: json }),
          save: (name, data) => window.webkit.messageHandlers.zino.postMessage({ save: name, data }),
        };
        """
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let body = message.body as? [String: Any] else { return }
        if let json = body["keep"] as? String {
            try? FileManager.default.createDirectory(at: store.deletingLastPathComponent(), withIntermediateDirectories: true)
            try? Data(json.utf8).write(to: store, options: .atomic)
        } else if let name = body["save"] as? String, let text = body["data"] as? String, let data = Data(base64Encoded: text) {
            let file = FileManager.default.temporaryDirectory.appendingPathComponent((name as NSString).lastPathComponent)
            guard (try? data.write(to: file, options: .atomic)) != nil, let web, let root = web.window?.rootViewController else { return }
            let sheet = UIActivityViewController(activityItems: [file], applicationActivities: nil)
            sheet.popoverPresentationController?.sourceView = web  // iPad shows it as a bubble
            sheet.popoverPresentationController?.sourceRect = CGRect(x: web.bounds.midX, y: web.bounds.maxY - 40, width: 1, height: 1)
            root.present(sheet, animated: true)
        }
    }

    func webView(_ web: WKWebView, decidePolicyFor action: WKNavigationAction, decisionHandler: @escaping @MainActor (WKNavigationActionPolicy) -> Void) {
        guard let url = action.request.url, url.scheme == "http" || url.scheme == "https" else { return decisionHandler(.allow) }
        UIApplication.shared.open(url)
        decisionHandler(.cancel)
    }

    func webViewWebContentProcessDidTerminate(_ web: WKWebView) { web.reload() }
}
