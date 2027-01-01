/** ZINO_WINE=folder uses the finished Windows program instead (build/Zino Studio.exe), with Wine keeping its things in that folder.
 *  Starts the PC Studio without its window and gives its address, for tests:  await nativeStudio({ quality: 0 }) */
import { spawn } from 'node:child_process'
import { mkdirSync, mkdtempSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'

const wine = process.env.ZINO_WINE, place = (p) => (wine && p.startsWith('/') ? 'Z:' + p.replaceAll('/', '\\') : p)
const root = join(import.meta.dirname, '../..')
export function nativeStudio({ program = wine ? join(root, 'build/Zino Studio.exe') : join(root, 'build/native/zino_studio'), settings = { quality: 0 }, args = [], pages = !wine, run = wine ? ['/usr/lib/wine/wine64'] : [], dir = mkdtempSync(join(tmpdir(), 'zino-pc-')) } = {}) {
  const data = join(dir, 'data'), games = join(dir, 'games')
  mkdirSync(data, { recursive: true })
  writeFileSync(join(data, 'settings.json'), JSON.stringify(settings))
  const all = [...run, program, '--no-window', '--data', place(data), '--games', place(games), ...(pages ? ['--pages', join(root, 'studio/dist')] : []), ...args.map(place)]
  const p = spawn(all[0], all.slice(1), { stdio: ['ignore', 'pipe', 'pipe'], ...(wine && { env: { HOME: wine, PATH: '/usr/bin:/bin', DISPLAY: process.env.DISPLAY, WINEPREFIX: join(wine, 'prefix'), WINEDEBUG: '-all', ZINO_QUIET: '1' } }) })
  return new Promise((ok, no) => {
    let out = '', err = ''
    p.stdout.on('data', (d) => { out += d; const m = /http:\S+/.exec(out); if (m) ok({ url: m[0], dir, data, games, process: p, close: () => p.kill() }) })
    p.stderr.on('data', (d) => { err += d })
    p.on('exit', (c) => no(new Error(`The Studio ended with ${c}: ${err}`)))
  })
}
