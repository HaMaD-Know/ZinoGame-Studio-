/** What only the PC Studio does: games as files, one window, its own little server. Needs a display (Xvfb is enough):
 *  node test/pc.mjs [program and its arguments] */
import assert from 'node:assert/strict'
import { createRequire } from 'node:module'
import { existsSync, readFileSync, readdirSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { request } from 'node:http'
import { nativeStudio } from './native.mjs'

const { chromium } = (() => { try { return createRequire(import.meta.url)('playwright') } catch { return createRequire('/opt/')('playwright') } })()
const sleep = (ms) => new Promise((r) => setTimeout(r, ms)), until = async (f, what) => { for (let i = 0; i < 80; i++) { if (await f()) return; await sleep(250) } throw new Error('never: ' + what) }
const ok = (s) => console.log('ok   ' + s), zino = (s) => readdirSync(s.games).filter((f) => f.endsWith('.zino')).sort()
const browser = await chromium.launch()
const enter = async (s) => {
  const p = await (await browser.newContext({ viewport: { width: 1100, height: 700 } })).newPage()
  p.on('pageerror', (e) => { console.log('FAIL page', e.stack); process.exitCode = 1 })
  await p.goto(s.url)
  await p.waitForFunction('window.zino?.store.getState().ready', null, { timeout: 30000 })
  return p
}
const state = (p, f) => p.evaluate(`(${f})(window.zino.store.getState(), window.zino)`)

const s = await nativeStudio({ args: ['--save-to', '/tmp'] })
try {
  const u = new URL(s.url)
  const ask = (path, headers = {}, method = 'GET') => new Promise((r) => request({ host: '127.0.0.1', port: u.port, path, method, headers: { host: u.host, ...headers } }, (a) => { a.resume(); r(a.statusCode) }).on('error', () => r(0)).end())
  assert.equal(await ask(u.pathname), 200)
  assert.notEqual(await ask('/'), 200)
  assert.notEqual(await ask('/' + '0'.repeat(32) + '/'), 200)
  assert.notEqual(await ask(u.pathname, { host: 'evil.example' }), 200)
  assert.notEqual(await ask(u.pathname + 'pc/list', { origin: 'https://evil.example' }, 'POST'), 200)
  assert.notEqual(await ask(u.pathname + '../../../../etc/passwd'), 200)
  ok('other websites and programs cannot use the server')

  let p = await enter(s)
  assert.equal(await p.evaluate('zinoPC.engine'), true)
  await p.getByRole('button', { name: 'Empty project' }).click()
  await p.getByRole('textbox').last().fill('First try')
  await p.keyboard.press('Enter')
  await until(() => zino(s).length === 1, 'the first file')
  const first = zino(s)[0]
  await p.evaluate(`zino.edit('name', (p) => ({ ...p, name: 'Moon: Base?' }))`)
  await until(() => zino(s).some((f) => f.startsWith('Moon')), 'the file named after the game, now ' + zino(s))
  assert.equal(zino(s).length, 1); assert.equal(first, 'First try.zino'); assert(!existsSync(join(s.games, first)))
  assert.equal(await p.title(), 'Moon: Base? - Zino Studio')
  ok('a game is one file, named after the game: ' + zino(s)[0])

  await p.getByRole('button', { name: 'Play in its own window' }).click()
  const inner = () => readdirSync('/proc').filter((n) => +n).some((n) => { try { return readFileSync(`/proc/${n}/cmdline`, 'latin1').includes('--play-game') } catch { return false } })
  if (process.platform === 'linux') { await until(inner, 'the game in its own window'); await sleep(2500); assert(inner(), 'the game is still running') }
  ok('the game runs in a window of its own')

  // leaving right after a change keeps the change
  await p.evaluate(`zino.edit('g', (p) => ({ ...p, scenes: p.scenes.map((s) => ({ ...s, env: { ...s.env, gravity: 7 } })) }))`)
  await p.evaluate('zinoLeave()').catch(() => {})
  await until(() => s.process.exitCode !== null, 'the end of the program')
  assert(readFileSync(join(s.games, zino(s)[0]), 'utf8').includes('"gravity":7'))
  ok('closing saves the last change first')
  await p.context().close()
} catch (e) { console.log('FAIL', e.stack); process.exitCode = 1 } finally { for (const c of browser.contexts()) await c.close(); s.close() }

// another start: the same games, one from elsewhere, and deleting
const outside = join(s.dir, 'Elsewhere.zino')
writeFileSync(outside, readFileSync(join(s.games, zino(s)[0]), 'utf8').replace('Moon: Base?', 'Elsewhere'))
const t = await nativeStudio({ args: [outside], dir: s.dir })
try {
  const p = await enter(t)
  await until(() => state(p, '(s) => s.project?.name === "Elsewhere"'), 'the file given at the start')
  ok('a .zino file opens with the program')
  await p.evaluate(`zino.edit('g', (p) => ({ ...p, scenes: p.scenes.map((s) => ({ ...s, env: { ...s.env, gravity: 9 } })) }))`)
  await until(() => readFileSync(outside, 'utf8').includes('"gravity":9'), 'the change in that file')
  ok('changes go back into that file')
  await p.evaluate('zino.store.setState({ projectId: "" })')
  await p.getByRole('button', { name: 'Delete Elsewhere' }).click()
  await p.getByRole('button', { name: 'Take off' }).click()
  await p.getByRole('button', { name: 'Delete Elsewhere' }).waitFor({ state: 'detached' })
  assert(existsSync(outside))
  await p.getByRole('button', { name: /^Delete Moon/ }).click()
  await p.getByRole('button', { name: 'Delete', exact: true }).click()
  await until(() => zino(t).length === 0, 'the deleted file gone')
  ok('deleting removes the file; a file from elsewhere only leaves the list')
} catch (e) { console.log('FAIL', e.stack); process.exitCode = 1 } finally { t.close() }
await browser.close()
console.log(process.exitCode ? 'Some PC checks failed' : 'All PC checks passed')
process.exit()
