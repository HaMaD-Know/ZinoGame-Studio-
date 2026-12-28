/** Packs an app for iPhone and iPad around the ready-made shell. Apple only lets it run once its owner has signed it. */
import { appIdProblem, versionProblem, xml, type AppOptions, type FileSet } from './apps'
import { zipped } from './apk'
import { open, type Shell } from './shells'

/** The icon files iOS looks for, and their width. */
export const IOS_ICONS: Record<string, number> = { 'AppIcon60x60@2x.png': 120, 'AppIcon60x60@3x.png': 180, 'AppIcon76x76@2x~ipad.png': 152, 'AppIcon83.5x83.5@2x~ipad.png': 167 }

type Value = string | number | boolean | Value[] | { [k: string]: Value }
const plist = (v: Value): string =>
  typeof v === 'string' ? `<string>${xml(v)}</string>` : typeof v === 'number' ? `<integer>${v}</integer>` : typeof v === 'boolean' ? `<${v}/>`
    : Array.isArray(v) ? `<array>${v.map(plist).join('')}</array>` : `<dict>${Object.entries(v).map(([k, x]) => `<key>${xml(k)}</key>${plist(x)}`).join('\n')}</dict>`

export function iphoneApp(shell: Shell, game: FileSet, icons: FileSet, o: AppOptions) {
  const problem = appIdProblem(o.id) || versionProblem(o.version)
  if (problem) throw new Error(problem)
  const sides = ['UIInterfaceOrientationLandscapeLeft', 'UIInterfaceOrientationLandscapeRight'], up = ['UIInterfaceOrientationPortrait'], down = [...up, 'UIInterfaceOrientationPortraitUpsideDown']
  const ways = (portrait: string[]) => (o.orientation === 'landscape' ? sides : o.orientation === 'portrait' ? portrait : [...portrait, ...sides])
  const info: Value = {
    CFBundleDevelopmentRegion: 'en', CFBundleDisplayName: o.name, CFBundleExecutable: 'Game', CFBundleIdentifier: o.id, CFBundleInfoDictionaryVersion: '6.0', CFBundleName: o.name.slice(0, 15),
    CFBundlePackageType: 'APPL', CFBundleShortVersionString: o.version, CFBundleVersion: String(o.build), CFBundleSupportedPlatforms: ['iPhoneOS'], DTPlatformName: 'iphoneos',
    LSRequiresIPhoneOS: true, MinimumOSVersion: '15.0', UIDeviceFamily: [1, 2], UIRequiredDeviceCapabilities: ['arm64'], ITSAppUsesNonExemptEncryption: false,
    LSApplicationCategoryType: 'public.app-category.games', UILaunchScreen: {}, UIStatusBarHidden: true, UIRequiresFullScreen: o.orientation !== 'any',
    UISupportedInterfaceOrientations: ways(up), 'UISupportedInterfaceOrientations~ipad': ways(down),
    CFBundleIcons: { CFBundlePrimaryIcon: { CFBundleIconFiles: ['AppIcon60x60'], CFBundleIconName: 'AppIcon' } },
    'CFBundleIcons~ipad': { CFBundlePrimaryIcon: { CFBundleIconFiles: ['AppIcon60x60', 'AppIcon76x76', 'AppIcon83.5x83.5'], CFBundleIconName: 'AppIcon' } },
  }
  const text = new TextEncoder(), top = 'Payload/Game.app/', out: FileSet = {
    [top + 'Info.plist']: text.encode(`<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n<plist version="1.0">\n${plist(info)}\n</plist>\n`),
    [top + 'PkgInfo']: text.encode('APPL????'), [top + 'Game']: open(shell),
  }
  for (const [name, png] of Object.entries(icons)) out[top + name] = png
  for (const [path, body] of Object.entries(game)) out[top + 'game/' + path] = body
  return zipped(out, top + 'Game')
}
