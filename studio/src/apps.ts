/** Turns a finished game into projects for the app stores: one for Android Studio, one for Xcode. Plain functions, so the Studio and the command line share them. */
export interface AppOptions {
  name: string
  id: string
  version: string
  build: number
  orientation: 'any' | 'landscape' | 'portrait'
}
export type FileSet = Record<string, Uint8Array>
export interface Icons { app: Uint8Array; front: Uint8Array }  // 1024 pixels without see-through parts, and 432 pixels

const COLOR = '#1d1622'
export const xml = (s: string) => s.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]!)
const quoted = (s: string) => `"${s.replace(/[\\"]/g, '\\$&').replace(/[\r\n\t]/g, ' ')}"`

/** A name like com.maya.coinisland, which both stores accept. */
export const appIdProblem = (id: string) =>
  !/^[a-z0-9.]+$/.test(id) ? 'Use only small letters, digits and dots'
    : !/^[a-z][a-z0-9]*(\.[a-z][a-z0-9]*)+$/.test(id) ? 'Use at least two words with a dot between them. Each starts with a letter'
      : /^com\.example\b/.test(id) ? 'Google Play refuses names that start with com.example' : ''
export const versionProblem = (v: string) => (/^\d{1,4}(\.\d{1,4}){0,2}$/.test(v) ? '' : 'Write it like 1.0 or 1.2.3')
export const suggestId = (name: string) => 'com.mygames.' + (name.normalize('NFKD').toLowerCase().replace(/[^a-z0-9]/g, '').replace(/^\d+/, '') || 'game')

function iosSettings(o: AppOptions) {
  const sides = 'UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight', up = 'UIInterfaceOrientationPortrait'
  const phone = o.orientation === 'landscape' ? sides : o.orientation === 'portrait' ? up : `${up} ${sides}`
  const pad = o.orientation === 'landscape' ? sides : o.orientation === 'portrait' ? `${up} UIInterfaceOrientationPortraitUpsideDown` : `${up} UIInterfaceOrientationPortraitUpsideDown ${sides}`
  const all: Record<string, string> = {
    ASSETCATALOG_COMPILER_APPICON_NAME: 'AppIcon', CODE_SIGN_STYLE: 'Automatic', CURRENT_PROJECT_VERSION: String(o.build), GENERATE_INFOPLIST_FILE: 'YES',
    INFOPLIST_KEY_CFBundleDisplayName: quoted(o.name), INFOPLIST_KEY_ITSAppUsesNonExemptEncryption: 'NO', INFOPLIST_KEY_LSApplicationCategoryType: '"public.app-category.games"',
    INFOPLIST_KEY_UIApplicationSceneManifest_Generation: 'YES', INFOPLIST_KEY_UILaunchScreen_Generation: 'YES', INFOPLIST_KEY_UIStatusBarHidden: 'YES',
    ...(o.orientation !== 'any' && { INFOPLIST_KEY_UIRequiresFullScreen: 'YES' }),  // the App Store asks for this when an iPad app doesn't turn every way
    INFOPLIST_KEY_UISupportedInterfaceOrientations_iPad: quoted(pad), INFOPLIST_KEY_UISupportedInterfaceOrientations_iPhone: quoted(phone),
    LD_RUNPATH_SEARCH_PATHS: '("$(inherited)", "@executable_path/Frameworks", )', MARKETING_VERSION: o.version, PRODUCT_BUNDLE_IDENTIFIER: o.id, PRODUCT_NAME: '"$(TARGET_NAME)"',
    SWIFT_VERSION: '5.0', TARGETED_DEVICE_FAMILY: '"1,2"',
  }
  return Object.entries(all).map(([k, v]) => `${k} = ${v}; `).join('')
}

/** `templates` are the files of src/app with their paths, `game` is a website with index.html at the top. */
export function appFiles(templates: Record<string, string>, game: FileSet, icons: Icons, o: AppOptions): FileSet {
  const problem = appIdProblem(o.id) || versionProblem(o.version)
  if (problem) throw new Error(problem)
  const part = (i: number) => (parseInt(COLOR.slice(1 + i * 2, 3 + i * 2), 16) / 255).toFixed(3)
  const words: Record<string, string> = {
    ID: o.id, VERSION: o.version, BUILD: String(o.build), COLOR, RED: part(0), GREEN: part(1), BLUE: part(2), IOS_SETTINGS: iosSettings(o),
    ANDROID_ORIENTATION: { any: 'fullUser', landscape: 'sensorLandscape', portrait: 'sensorPortrait' }[o.orientation],
  }
  const out: FileSet = {}, text = new TextEncoder()
  for (const [path, body] of Object.entries(templates)) {
    // in Android's texts a backslash protects quotes and a leading @ or ?
    const name = path.endsWith('values.xml') ? xml(o.name.replace(/[\\'"]/g, '\\$&').replace(/^[@?]/, '\\$&')) : o.name
    out[path === 'apps.yml' ? '.github/workflows/apps.yml' : path] = text.encode(body.replace(/%([A-Z_]+)%/g, (all, k) => (k === 'NAME' ? name : words[k] ?? all)))
  }
  for (const [path, data] of Object.entries(game)) out['game/' + path] = data
  out['ios/Game/Assets.xcassets/AppIcon.appiconset/icon.png'] = icons.app
  out['android/app/src/main/res/mipmap-xxxhdpi/icon_front.png'] = icons.front
  out['.gitignore'] = text.encode('build/\n.gradle/\n.idea/\nlocal.properties\nkeystore.properties\n*.jks\n*.keystore\nxcuserdata/\n.DS_Store\n')
  return out
}

/** What makes a website installable and playable without internet. */
export function offlineFiles(files: string[], name: string, version: string, orientation = 'any'): Record<string, string> {
  return {
    'manifest.json': JSON.stringify({
      name, short_name: name.slice(0, 24), start_url: './', scope: './', display: 'fullscreen', orientation, background_color: COLOR, theme_color: COLOR,
      icons: [192, 512].flatMap((n) => ['any', 'maskable'].map((purpose) => ({ src: `icon-${n}.png`, sizes: `${n}x${n}`, type: 'image/png', purpose }))),
    }, null, 1),
    'sw.js': `// Keeps the whole game on the device, so it also starts without internet.
const NAME = ${JSON.stringify('zino-' + version)}, FILES = ${JSON.stringify(['./', ...files])}
self.addEventListener('install', (e) => e.waitUntil(caches.open(NAME).then((c) => c.addAll(FILES.map((f) => new Request(f, { cache: 'reload' })))).then(() => self.skipWaiting())))
self.addEventListener('activate', (e) => e.waitUntil(caches.keys().then((all) => Promise.all(all.filter((k) => k.startsWith('zino-') && k !== NAME).map((k) => caches.delete(k)))).then(() => self.clients.claim())))
self.addEventListener('fetch', (e) => {
  if (e.request.method !== 'GET' || new URL(e.request.url).origin !== location.origin) return
  e.respondWith(caches.open(NAME).then((c) => c.match(e.request, { ignoreSearch: true })).then((r) => r || fetch(e.request)))
})
`,
  }
}
