import { execFileSync } from 'node:child_process'
import { existsSync, mkdtempSync, readdirSync, readFileSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { unzipSync } from 'fflate'
import { describe, expect, it } from 'vitest'
import { androidApp, crc32, newKey } from '../src/apk'
import { iphoneApp } from '../src/ipa'
import { windowsGame, type Shell } from '../src/shells'

const shell = (n: string): Shell => JSON.parse(readFileSync(new URL(`../public/shells/${n}.json`, import.meta.url), 'utf8'))
const dir = mkdtempSync(join(tmpdir(), 'zino-')), text = (s: string) => new TextEncoder().encode(s)
const o = { name: 'Süße “Fahrt” <&> खेल', id: 'com.maya.fahrt', version: '2.1.3', build: 7, orientation: 'landscape' as const }
const game = { 'index.html': text('<h1>Hi</h1>'), 'engine/zino.wasm': new Uint8Array(2_500_000).map((_, i) => (i * i) >> 7), 'game.json': text('{"name":"x"}') }
const png = new Uint8Array(Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC', 'base64'))
const sdk = process.env.ANDROID_HOME ?? '/opt/zt/android', tools = existsSync(join(sdk, 'build-tools')) ? join(sdk, 'build-tools', readdirSync(join(sdk, 'build-tools')).sort().at(-1)!) : ''

describe('Windows program', () => {
  it('carries the game, its name, version and icon', () => {
    const s = shell('windows'), exe = Buffer.from(windowsGame(s, '{"name":"Fahrt"}', { name: 'Fahrt', version: '2.1.3' }, (n) => new Uint8Array(n * n * 4).map((_, i) => [10, 20, 30, 255][i % 4])))
    expect(exe.subarray(-24, -16).toString()).toBe('"Fahrt"}')
    expect(exe.subarray(-16, -8).toString()).toBe('ZINOGAME')
    expect(Number(exe.readBigUInt64LE(exe.length - 8))).toBe(16)
    expect(exe.includes(Buffer.from('ZINO-NAME', 'utf16le')) || exe.includes('ZINOICON')).toBe(false)
    expect(exe.subarray(0, exe.length - 32).includes('ZINOGAME')).toBe(false)
    expect([...exe.subarray(s.icons![0].at, s.icons![0].at + 4)]).toEqual([30, 20, 10, 255])
    expect(exe.readUInt32LE(s.version!)).toBe(0x20001)
  })
})
describe('Android app', () => {
  it('is a zip Android accepts', async () => {
    const key = await newKey(o.name), apk = await androidApp(shell('android'), game, png, o, key), inside = unzipSync(apk), file = join(dir, 'game.apk')
    expect(inside['assets/engine/zino.wasm']).toEqual(game['engine/zino.wasm'])
    expect(crc32(text('123456789'))).toBe(0xcbf43926)
    if (!tools) return
    writeFileSync(file, apk)
    writeFileSync(join(dir, 'cert.der'), Buffer.from(key.cert, 'base64'))
    const run = (tool: string, ...a: string[]) => execFileSync(join(tools, tool), a, { encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] })
    const about = run('aapt2', 'dump', 'badging', file)
    expect(about).toContain("package: name='com.maya.fahrt' versionCode='7' versionName='2.1.3'")
    expect(about).toContain(`application-label:'${o.name}'`)
    expect(about).toContain("launchable-activity: name='app.zino.shell.MainActivity'")
    expect(run('aapt2', 'dump', 'xmltree', '--file', 'AndroidManifest.xml', file)).toContain('screenOrientation(0x0101001e)=6')
    run('zipalign', '-c', '4', file)
    expect(run('apksigner', 'verify', '--verbose', '--print-certs', file)).toMatch(/v2 scheme[^\n]*true/)
    // the same key signs the update, and a changed file is noticed
    const next = await androidApp(shell('android'), game, png, { ...o, build: 8 }, key)
    expect(next.length).toBe(apk.length)
    apk[apk.length >> 2] ^= 1
    writeFileSync(file, apk)
    expect(() => run('apksigner', 'verify', file)).toThrow()
    expect(execFileSync('openssl', ['x509', '-inform', 'der', '-in', join(dir, 'cert.der'), '-noout', '-dates'], { encoding: 'utf8' })).toContain('2065')
  }, 60000)
})
describe('iPhone app', () => {
  it('holds the program, the game and what iOS needs to know', () => {
    const file = join(dir, 'game.ipa'), ipa = iphoneApp(shell('ios'), game, { 'AppIcon60x60@2x.png': png }, o), inside = unzipSync(ipa)
    writeFileSync(file, ipa)
    const about = JSON.parse(execFileSync('python3', ['-I', '-c', `import zipfile,plistlib,json,sys
z=zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None
p=plistlib.loads(z.read('Payload/Game.app/Info.plist')); p['mode']=oct(z.getinfo('Payload/Game.app/Game').external_attr>>16); print(json.dumps(p))`, file], { encoding: 'utf8' }))
    expect(about).toMatchObject({ CFBundleDisplayName: o.name, CFBundleIdentifier: 'com.maya.fahrt', CFBundleExecutable: 'Game', CFBundleVersion: '7', mode: '0o100755', UIDeviceFamily: [1, 2] })
    expect(about.UISupportedInterfaceOrientations).toEqual(['UIInterfaceOrientationLandscapeLeft', 'UIInterfaceOrientationLandscapeRight'])
    const program = Buffer.from(inside['Payload/Game.app/Game'])
    expect([program.readUInt32LE(0), program.readUInt32LE(4), program.readUInt32LE(12)]).toEqual([0xfeedfacf, 0x0100000c, 2])  // 64-bit, ARM, a program
    expect(inside['Payload/Game.app/game/game.json']).toEqual(game['game.json'])
  })
})
