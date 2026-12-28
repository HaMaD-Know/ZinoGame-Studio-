// The iPhone and iPad app that the Studio turns into games: one full-screen web view with the game's files, like
// studio/src/app/ios/Game/Game.swift. It is built without Apple's SDK, so what it uses from iOS is declared here, and
// classes are looked up by name when the app runs. Only NSObject and UIViewController are linked.
typedef double CGFloat;
typedef long NSInteger;
typedef unsigned long NSUInteger;
typedef _Bool BOOL;
typedef struct { CGFloat x, y; } CGPoint;
typedef struct { CGFloat width, height; } CGSize;
typedef struct { CGPoint origin; CGSize size; } CGRect;
#define YES ((BOOL)1)
#define NO ((BOOL)0)
#define nil ((id)0)
#define C(name) objc_getClass(#name)
extern Class objc_getClass(const char*);
extern int UIApplicationMain(int, char**, id, id);

__attribute__((objc_root_class)) @interface NSObject
+ (instancetype)alloc;
+ (instancetype)new;
- (instancetype)init;
- (BOOL)isKindOfClass:(Class)c;
- (id)description;
@end
@interface NSString : NSObject
- (BOOL)isEqualToString:(NSString*)s;
- (BOOL)containsString:(NSString*)s;
- (NSString*)lowercaseString;
- (NSString*)pathExtension;
- (NSString*)lastPathComponent;
- (NSString*)substringFromIndex:(NSUInteger)i;
- (NSString*)stringByAppendingPathComponent:(NSString*)s;
- (NSString*)stringByAppendingString:(NSString*)s;
- (NSUInteger)length;
- (id)dataUsingEncoding:(NSUInteger)e;
@end
@interface NSURL : NSObject
+ (NSURL*)URLWithString:(NSString*)s;
+ (NSURL*)fileURLWithPath:(NSString*)s;
- (NSString*)path;
- (NSString*)scheme;
@end
@interface NSURLRequest : NSObject
+ (NSURLRequest*)requestWithURL:(NSURL*)u;
- (NSURL*)URL;
@end
@interface NSData : NSObject
+ (NSData*)data;
+ (NSData*)dataWithContentsOfFile:(NSString*)p;
- (instancetype)initWithBase64EncodedString:(NSString*)s options:(NSUInteger)o;
- (NSString*)base64EncodedStringWithOptions:(NSUInteger)o;
- (NSUInteger)length;
- (BOOL)writeToFile:(NSString*)p atomically:(BOOL)a;
@end
@interface NSNumber : NSObject
+ (NSNumber*)numberWithUnsignedInteger:(NSUInteger)n;
- (NSString*)stringValue;
@end
@interface NSMutableDictionary : NSObject
+ (instancetype)dictionary;
- (void)setObject:(id)o forKey:(id)k;
- (id)objectForKey:(id)k;
@end
@interface NSArray : NSObject
+ (instancetype)arrayWithObject:(id)o;
- (id)objectAtIndex:(NSUInteger)i;
@end
@interface NSHTTPURLResponse : NSObject
- (instancetype)initWithURL:(NSURL*)u statusCode:(NSInteger)c HTTPVersion:(NSString*)v headerFields:(NSMutableDictionary*)h;
@end
@interface NSBundle : NSObject
+ (NSBundle*)mainBundle;
- (NSString*)resourcePath;
@end
@interface NSFileManager : NSObject
+ (NSFileManager*)defaultManager;
- (NSArray*)URLsForDirectory:(NSUInteger)d inDomains:(NSUInteger)m;
- (BOOL)createDirectoryAtPath:(NSString*)p withIntermediateDirectories:(BOOL)i attributes:(id)a error:(id*)e;
@end
@interface UIColor : NSObject
+ (UIColor*)colorWithRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a;
@end
@interface UIView : NSObject
- (void)setBackgroundColor:(UIColor*)c;
- (void)setOpaque:(BOOL)o;
- (CGRect)bounds;
@end
@interface UIScrollView : UIView
- (void)setScrollEnabled:(BOOL)on;
- (void)setContentInsetAdjustmentBehavior:(NSInteger)b;
@end
@interface UIPopoverPresentationController : NSObject
- (void)setSourceView:(UIView*)v;
- (void)setSourceRect:(CGRect)r;
@end
@interface UIViewController : NSObject
- (void)setView:(UIView*)v;
- (void)presentViewController:(UIViewController*)c animated:(BOOL)a completion:(void (^)(void))done;
- (UIPopoverPresentationController*)popoverPresentationController;
@end
@interface UIActivityViewController : UIViewController
- (instancetype)initWithActivityItems:(NSArray*)i applicationActivities:(NSArray*)a;
@end
@interface UIScreen : NSObject
+ (UIScreen*)mainScreen;
- (CGRect)bounds;
@end
@interface UIWindow : UIView
- (instancetype)initWithFrame:(CGRect)f;
- (void)setRootViewController:(UIViewController*)c;
- (void)makeKeyAndVisible;
@end
@interface UIApplication : NSObject
+ (UIApplication*)sharedApplication;
- (void)setIdleTimerDisabled:(BOOL)on;
- (void)openURL:(NSURL*)u options:(NSMutableDictionary*)o completionHandler:(void (^)(BOOL))done;
@end
@interface WKUserScript : NSObject
- (instancetype)initWithSource:(NSString*)s injectionTime:(NSInteger)t forMainFrameOnly:(BOOL)m;
@end
@interface WKUserContentController : NSObject
- (void)addUserScript:(WKUserScript*)s;
- (void)addScriptMessageHandler:(id)h name:(NSString*)n;
@end
@interface WKWebViewConfiguration : NSObject
- (void)setURLSchemeHandler:(id)h forURLScheme:(NSString*)s;
- (void)setMediaTypesRequiringUserActionForPlayback:(NSUInteger)t;
- (void)setAllowsInlineMediaPlayback:(BOOL)on;
- (WKUserContentController*)userContentController;
@end
@interface WKWebView : UIView
- (instancetype)initWithFrame:(CGRect)f configuration:(WKWebViewConfiguration*)c;
- (UIScrollView*)scrollView;
- (void)setNavigationDelegate:(id)d;
- (id)loadRequest:(NSURLRequest*)r;
- (id)reload;
@end
@interface WKScriptMessage : NSObject
- (id)body;
@end
@interface WKNavigationAction : NSObject
- (NSURLRequest*)request;
@end
@protocol WKURLSchemeTask
- (NSURLRequest*)request;
- (void)didReceiveResponse:(id)r;
- (void)didReceiveData:(NSData*)d;
- (void)didFinish;
@end

extern NSString* NSTemporaryDirectory(void);
static NSString* saves(void) {
  NSURL* dir = [[[C(NSFileManager) defaultManager] URLsForDirectory:14 inDomains:1] objectAtIndex:0];  // Application Support of this person
  [[C(NSFileManager) defaultManager] createDirectoryAtPath:[dir path] withIntermediateDirectories:YES attributes:nil error:0];
  return [[dir path] stringByAppendingPathComponent:@"saves.json"];
}
static UIColor* back(void) { return [C(UIColor) colorWithRed:29 / 255.0 green:22 / 255.0 blue:34 / 255.0 alpha:1]; }

@interface ZinoScreen : UIViewController
@end
@implementation ZinoScreen
- (BOOL)prefersStatusBarHidden { return YES; }
- (BOOL)prefersHomeIndicatorAutoHidden { return NO; }  // two swipes to leave, which works together with the line below
- (NSUInteger)preferredScreenEdgesDeferringSystemGestures { return 15; }
@end

/// Answers the page's requests with files from the "game" folder, and what the page calls as window.zinoApp.
@interface ZinoGame : NSObject {
  UIWindow* window_;
  WKWebView* web_;
  ZinoScreen* screen_;
}
@end
@implementation ZinoGame
- (BOOL)application:(UIApplication*)app didFinishLaunchingWithOptions:(id)options {
  WKWebViewConfiguration* config = [C(WKWebViewConfiguration) new];
  [config setURLSchemeHandler:self forURLScheme:@"zino"];
  [config setMediaTypesRequiringUserActionForPlayback:0];
  [config setAllowsInlineMediaPlayback:YES];
  NSData* kept = [C(NSData) dataWithContentsOfFile:saves()];
  NSString* script = @"window.zinoApp={kept:()=>new TextDecoder().decode(Uint8Array.from(atob('";
  script = [script stringByAppendingString:kept ? [kept base64EncodedStringWithOptions:0] : @"e30="];
  script = [script stringByAppendingString:@"'),(c)=>c.charCodeAt(0))),keep:(json)=>window.webkit.messageHandlers.zino.postMessage({keep:json}),save:(name,data)=>window.webkit.messageHandlers.zino.postMessage({save:name,data})};"];
  WKUserContentController* user = [config userContentController];
  [user addScriptMessageHandler:self name:@"zino"];
  [user addUserScript:[[C(WKUserScript) alloc] initWithSource:script injectionTime:0 forMainFrameOnly:YES]];
  CGRect all = [[C(UIScreen) mainScreen] bounds];
  web_ = [[C(WKWebView) alloc] initWithFrame:all configuration:config];
  [web_ setOpaque:NO];
  [web_ setBackgroundColor:back()];
  [[web_ scrollView] setScrollEnabled:NO];
  [[web_ scrollView] setContentInsetAdjustmentBehavior:2];
  [web_ setNavigationDelegate:self];
  screen_ = [[ZinoScreen alloc] init];
  [screen_ setView:web_];
  window_ = [[C(UIWindow) alloc] initWithFrame:all];
  [window_ setBackgroundColor:back()];
  [window_ setRootViewController:screen_];
  [window_ makeKeyAndVisible];
  [app setIdleTimerDisabled:YES];
  [web_ loadRequest:[C(NSURLRequest) requestWithURL:[C(NSURL) URLWithString:@"zino://game/index.html"]]];
  return YES;
}
- (UIWindow*)window { return window_; }
- (void)setWindow:(UIWindow*)w { window_ = w; }

- (void)webView:(WKWebView*)web startURLSchemeTask:(id<WKURLSchemeTask>)task {
  NSURL* url = [[task request] URL];
  NSString* path = [url path];
  if ([path length] < 2) path = @"/index.html";
  NSString* file = [[[[C(NSBundle) mainBundle] resourcePath] stringByAppendingPathComponent:@"game"] stringByAppendingPathComponent:path];
  NSData* data = [path containsString:@".."] ? nil : [C(NSData) dataWithContentsOfFile:file];
  NSString *end = [[path pathExtension] lowercaseString], *type = @"application/octet-stream";
  NSString* const types[][2] = {{@"html", @"text/html"}, {@"js", @"text/javascript"}, {@"css", @"text/css"}, {@"json", @"application/json"}, {@"wasm", @"application/wasm"}, {@"svg", @"image/svg+xml"},
                                {@"png", @"image/png"}, {@"jpg", @"image/jpeg"}, {@"ttf", @"font/ttf"}, {@"gif", @"image/gif"}};
  for (int i = 0; i < 10; i++) if ([end isEqualToString:types[i][0]]) type = types[i][1];
  NSMutableDictionary* head = [C(NSMutableDictionary) dictionary];
  [head setObject:type forKey:@"Content-Type"];
  [head setObject:[[C(NSNumber) numberWithUnsignedInteger:[data length]] stringValue] forKey:@"Content-Length"];
  [head setObject:@"no-cache" forKey:@"Cache-Control"];
  [task didReceiveResponse:[[C(NSHTTPURLResponse) alloc] initWithURL:url statusCode:data ? 200 : 404 HTTPVersion:@"HTTP/1.1" headerFields:head]];
  [task didReceiveData:data ? data : [C(NSData) data]];
  [task didFinish];
}
- (void)webView:(WKWebView*)web stopURLSchemeTask:(id<WKURLSchemeTask>)task {}

- (void)userContentController:(WKUserContentController*)c didReceiveScriptMessage:(WKScriptMessage*)message {
  NSMutableDictionary* body = [message body];
  if (![body isKindOfClass:C(NSDictionary)]) return;
  NSString *json = [body objectForKey:@"keep"], *name = [body objectForKey:@"save"], *text = [body objectForKey:@"data"];
  if ([json isKindOfClass:C(NSString)]) { [[json dataUsingEncoding:4] writeToFile:saves() atomically:YES]; return; }
  if (![name isKindOfClass:C(NSString)] || ![text isKindOfClass:C(NSString)]) return;
  NSString* file = [NSTemporaryDirectory() stringByAppendingPathComponent:[name lastPathComponent]];
  if (![[[C(NSData) alloc] initWithBase64EncodedString:text options:0] writeToFile:file atomically:YES]) return;
  UIActivityViewController* sheet = [[C(UIActivityViewController) alloc] initWithActivityItems:[C(NSArray) arrayWithObject:[C(NSURL) fileURLWithPath:file]] applicationActivities:nil];
  CGRect b = [web_ bounds], at = {{b.size.width / 2, b.size.height - 40}, {1, 1}};
  [[sheet popoverPresentationController] setSourceView:web_];  // iPad shows it as a bubble
  [[sheet popoverPresentationController] setSourceRect:at];
  [screen_ presentViewController:sheet animated:YES completion:nil];
}

- (void)webView:(WKWebView*)web decidePolicyForNavigationAction:(WKNavigationAction*)action decisionHandler:(void (^)(NSInteger))answer {
  NSURL* url = [[action request] URL];
  NSString* kind = [[url scheme] lowercaseString];
  if (![kind isEqualToString:@"http"] && ![kind isEqualToString:@"https"]) { answer(1); return; }
  [[C(UIApplication) sharedApplication] openURL:url options:[C(NSMutableDictionary) dictionary] completionHandler:nil];
  answer(0);
}
- (void)webViewWebContentProcessDidTerminate:(WKWebView*)web { [web reload]; }
@end

int main(int argc, char** argv) {
  @autoreleasepool { return UIApplicationMain(argc, argv, nil, @"ZinoGame"); }
}
