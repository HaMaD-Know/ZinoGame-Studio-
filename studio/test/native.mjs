/** Starts the PC Studio without its window and gives its address, for tests:  await nativeStudio({ quality: 0 }) */
import { spawn } from 'node:child_process'
import { mkdirSync, mkdtempSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'

const root = join(import.meta.dirname, '../..')
export function nativeStudio({ program = join(root, 'build/native/zino_studio'), settings = { quality: 0 }, args = [], pages = true, run = [] } = {}) {
  const dir = mkdtempSync(join(tmpdir(), 'zino-pc-')), data = join(dir, 'data'), games = join(dir, 'games')
  mkdirSync(data)
  writeFileSync(join(data, 'settings.json'), JSON.stringify(settings))
  const all = [...run, program, '--no-window', '--data', data, '--games', games, ...(pages ? ['--pages', join(root, 'studio/dist')] : []), ...args]
  const p = spawn(all[0], all.slice(1), { stdio: ['ignore', 'pipe', 'pipe'] })
  return new Promise((ok, no) => {
    let out = '', err = ''
    p.stdout.on('data', (d) => { out += d; const m = /http:\S+/.exec(out); if (m) ok({ url: m[0], dir, data, games, process: p, close: () => p.kill() }) })
    p.stderr.on('data', (d) => { err += d })
    p.on('exit', (c) => no(new Error(`The Studio ended with ${c}: ${err}`)))
  })
}
