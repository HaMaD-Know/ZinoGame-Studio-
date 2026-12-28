package app.zino.shell;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.Base64;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.webkit.JavascriptInterface;
import android.webkit.RenderProcessGoneDetail;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.TextView;
import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.util.Map;

/** Shows the game full screen. All files come from the app itself, nothing is loaded from the internet. */
public class MainActivity extends Activity {
    private static final String HOST = "appassets.androidplatform.net";  // reserved by Google for files inside an app
    private static final Map<String, String> TYPES = Map.of(
            "html", "text/html", "js", "text/javascript", "css", "text/css", "json", "application/json", "wasm", "application/wasm",
            "svg", "image/svg+xml", "png", "image/png", "jpg", "image/jpeg", "ttf", "font/ttf", "gif", "image/gif");
    private static final int PICK = 1, SAVE = 2;
    private static long started;
    private WebView web;
    private ValueCallback<Uri[]> picking;
    private byte[] saving;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        web = new WebView(this);
        web.setBackgroundColor(getColor(R.color.back));
        web.setOverScrollMode(View.OVER_SCROLL_NEVER);
        web.getSettings().setJavaScriptEnabled(true);
        web.getSettings().setDomStorageEnabled(true);
        web.getSettings().setMediaPlaybackRequiresUserGesture(false);
        web.getSettings().setAllowFileAccess(false);
        web.getSettings().setTextZoom(100);
        web.addJavascriptInterface(new Bridge(), "zinoApp");
        web.setWebViewClient(new WebViewClient() {
            @Override public WebResourceResponse shouldInterceptRequest(WebView v, WebResourceRequest q) {
                return HOST.equals(q.getUrl().getHost()) ? file(q.getUrl().getPath()) : null;
            }
            @Override public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest q) {
                if (HOST.equals(q.getUrl().getHost())) return false;
                try { startActivity(new Intent(Intent.ACTION_VIEW, q.getUrl())); } catch (RuntimeException e) { /* no browser */ }
                return true;
            }
            /** Android ends the page's process when memory runs out. Start again, but don't keep trying if it happens right away. */
            @Override public boolean onRenderProcessGone(WebView v, RenderProcessGoneDetail d) {
                boolean soon = SystemClock.elapsedRealtime() - started < 30000;
                web = null;
                v.destroy();
                if (soon) setContentView(problem()); else recreate();
                return true;
            }
        });
        web.setWebChromeClient(new WebChromeClient() {
            @Override public boolean onShowFileChooser(WebView v, ValueCallback<Uri[]> done, FileChooserParams p) {
                if (picking != null) picking.onReceiveValue(null);
                picking = done;
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
                try { startActivityForResult(i, PICK); } catch (RuntimeException e) { picking = null; return false; }
                return true;
            }
        });
        setContentView(web);
        started = SystemClock.elapsedRealtime();
        web.loadUrl("https://" + HOST + "/index.html");
    }

    private TextView problem() {
        TextView t = new TextView(this);
        t.setText(R.string.problem);
        t.setTextSize(18);
        t.setTextColor(0xffffffff);
        t.setBackgroundColor(getColor(R.color.back));
        t.setGravity(Gravity.CENTER);
        t.setPadding(80, 80, 80, 80);
        return t;
    }

    private WebResourceResponse file(String path) {
        String name = path == null || path.equals("/") ? "index.html" : path.substring(1);
        try {
            WebResourceResponse r = new WebResourceResponse(TYPES.getOrDefault(name.substring(name.lastIndexOf('.') + 1), "application/octet-stream"), name.endsWith(".html") || name.endsWith(".js") || name.endsWith(".json") ? "utf-8" : null, getAssets().open(name));
            r.setResponseHeaders(Map.of("Cache-Control", "no-cache"));
            return r;
        } catch (IOException e) {
            WebResourceResponse r = new WebResourceResponse("text/plain", "utf-8", new ByteArrayInputStream(new byte[0]));
            r.setStatusCodeAndReasonPhrase(404, "Not found");
            return r;
        }
    }

    /** What the page can call as window.zinoApp. */
    private class Bridge {
        @JavascriptInterface public String kept() { return getPreferences(MODE_PRIVATE).getString("saves", "{}"); }
        @JavascriptInterface public void keep(String json) { getPreferences(MODE_PRIVATE).edit().putString("saves", json).apply(); }
        @JavascriptInterface public void save(String name, String base64) {
            byte[] data = Base64.decode(base64, Base64.DEFAULT);
            runOnUiThread(() -> {
                saving = data;
                Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("application/octet-stream").putExtra(Intent.EXTRA_TITLE, name);
                try { startActivityForResult(i, SAVE); } catch (RuntimeException e) { saving = null; }
            });
        }
    }

    @Override protected void onActivityResult(int code, int result, Intent data) {
        super.onActivityResult(code, result, data);
        if (code == PICK && picking != null) {
            Uri[] all = null;
            if (result == RESULT_OK && data != null) {
                if (data.getClipData() != null) {
                    all = new Uri[data.getClipData().getItemCount()];
                    for (int i = 0; i < all.length; i++) all[i] = data.getClipData().getItemAt(i).getUri();
                } else if (data.getData() != null) all = new Uri[]{data.getData()};
            }
            picking.onReceiveValue(all);
            picking = null;
        } else if (code == SAVE) {
            if (result == RESULT_OK && data != null && data.getData() != null && saving != null)
                try (OutputStream o = getContentResolver().openOutputStream(data.getData())) { if (o != null) o.write(saving); } catch (IOException e) { /* the place is full or gone */ }
            saving = null;
        }
    }

    @Override public void onWindowFocusChanged(boolean on) {
        super.onWindowFocusChanged(on);
        if (!on) return;
        if (android.os.Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController c = getWindow().getInsetsController();
            if (c == null) return;
            c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            c.hide(WindowInsets.Type.systemBars());
        } else hideBarsOld();
    }
    @SuppressWarnings("deprecation") private void hideBarsOld() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }
    @Override protected void onPause() { super.onPause(); if (web != null) web.onPause(); }
    @Override protected void onResume() { super.onResume(); if (web != null) web.onResume(); }
    @Override protected void onDestroy() { if (web != null) web.destroy(); super.onDestroy(); }
}
