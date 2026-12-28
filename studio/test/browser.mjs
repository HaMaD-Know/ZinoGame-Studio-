/** Uses the built Studio in a real browser. Run `npm run build` first, then `npm run test:browser` (needs Playwright with Chromium).
 *  Parts run side by side, each in its own browser context, on a small window because test machines rarely have a GPU. */
import { createServer } from 'node:http'
import { existsSync, readFileSync } from 'node:fs'
import { createRequire } from 'node:module'
import { dirname, join, normalize } from 'node:path'
import { fileURLToPath } from 'node:url'
import { unzipSync } from 'fflate'

const { chromium } = createRequire(import.meta.url)('playwright')
const dist = join(dirname(fileURLToPath(import.meta.url)), '../dist')
const MIME = { html: 'text/html', js: 'text/javascript', css: 'text/css', wasm: 'application/wasm', svg: 'image/svg+xml', jpg: 'image/jpeg', ttf: 'font/ttf' }
const serve = (read) => new Promise((done) => {
  const s = createServer((q, r) => {
    const path = decodeURIComponent(new URL(q.url, 'http://x').pathname).replace(/\/$/, '/index.html').slice(1), data = read(normalize(path))
    r.writeHead(data ? 200 : 404, { 'content-type': MIME[path.split('.').pop()] ?? 'application/octet-stream' }).end(data)
  }).listen(0, () => done({ url: `http://localhost:${s.address().port}/`, close: () => s.close() }))
})
const only = process.argv[2]
let failed = 0
const check = (part, name, ok, more = '') => { if (!ok) failed++; console.log(`${ok ? 'ok  ' : 'FAIL'} ${part}: ${name}${ok ? '' : ' ' + JSON.stringify(more).slice(0, 400)}`) }
const state = (p, f, a) => p.evaluate(`(${f})(window.zino.store.getState(), window.zino, ${JSON.stringify(a ?? null)})`)
const until = (p, f, ms = 40000) => p.waitForFunction(`(${f})(window.zino?.store.getState() ?? {}, window.zino)`, null, { timeout: ms, polling: 100 })
const objects = (p) => state(p, 's => s.project.scenes[0].objects.length')
/** The game is open and the 3D view stands still, so the page has the processor for itself. */
const PAUSED = '(s, z) => s.projectId && (z.host.running = false, true)'
const answer = async (p, text) => { if (text) await p.locator('dialog input').fill(text); await p.locator('dialog button.main').click() }
const bad = (p) => state(p, "s => [...s.logs.filter(l => l.kind === 'error').map(l => l.text), ...Object.values(s.problems).flat().map(e => e.text)]")

const parts = {
  async editing(p, t) {
    await p.getByRole('button', { name: 'New game' }).click()
    await answer(p, 'Test game')
    await until(p, PAUSED)
    const n = await objects(p)
    await p.getByRole('button', { name: 'Add', exact: true }).click()
    await p.locator('.add button', { hasText: /^Crate$/ }).click()
    t('adds a crate', (await objects(p)) === n + 1)
    await p.keyboard.press('Control+d')
    t('duplicates it', (await objects(p)) === n + 2)
    await p.keyboard.press('Delete')
    t('deletes it', (await objects(p)) === n + 1)
    await p.keyboard.press('Control+z')
    await p.keyboard.press('Control+Shift+z')
    t('undoes and redoes', (await objects(p)) === n + 1)
    await p.locator('.objects, .add').first().waitFor()
    await state(p, '(s, z) => z.store.setState({ selected: [s.project.scenes[0].objects.at(-1).id] })')
    await p.locator('.num.y input').first().fill('6')
    await p.keyboard.press('Enter')
    t('moves it by number', (await state(p, 's => s.project.scenes[0].objects.at(-1).pos[1]')) === 6)
    await state(p, '(s, z) => { z.host.running = true }')
    await p.getByRole('button', { name: 'Play', exact: true }).click()
    await until(p, "(s, z) => z.host.command('state').time > 1.5")
    t('it plays without errors', !(await bad(p)).length, await bad(p))
    await p.getByRole('button', { name: 'Stop', exact: true }).click()
    t('stopping puts everything back', (await state(p, 's => s.project.scenes[0].objects.at(-1).pos[1]')) === 6 && (await objects(p)) === n + 1)
    await p.keyboard.press('Control+s')
    await until(p, "(s) => s.saved === 'saved'")
    await p.reload()
    await until(p, '(s) => s.ready')
    await p.locator('.cards button', { hasText: 'Test game' }).first().click()
    await until(p, PAUSED)
    t('it is still there after a reload', (await objects(p)) === n + 1)
  },
  async code(p, t) {
    await p.getByRole('button', { name: 'Empty project' }).click()
    await answer(p, 'Code game')
    await until(p, PAUSED)
    await p.getByRole('button', { name: 'Code', exact: true }).click()
    await p.getByRole('button', { name: 'New C++' }).click()
    if (await p.locator('dialog[open]').count()) await answer(p)
    await p.locator('.editor .cm-content').click()
    await p.keyboard.press('Control+End')
    await p.keyboard.type('\nvoid onKey(string key) { jmp(3); }')
    await p.locator('.mistake', { hasText: "Did you mean 'jump'" }).waitFor({ timeout: 8000 })
    t('points out a mistake in C++', true)
    await p.getByRole('button', { name: 'New blocks' }).click()
    if (await p.locator('dialog[open]').count()) await answer(p)
    await p.locator('.blocklyToolboxCategory', { hasText: 'Motion' }).click()
    const drag = async (from, x, y) => {
      await p.mouse.move(from.x + 10, from.y + 10)
      await p.mouse.down()
      await p.mouse.move(x + 60, y + 40, { steps: 6 })
      await p.mouse.move(x, y, { steps: 6 })
      await p.mouse.up()
      await p.waitForTimeout(400)
    }
    await drag(await p.locator('.blocklyFlyout .blocklyDraggable').first().boundingBox(), 1130, 480)  // out of the drawer
    const hat = await p.locator('.blocklyMainBackground ~ * .blocklyDraggable, .blocklyWorkspace .blocklyDraggable').filter({ hasText: 'game starts' }).first().boundingBox()
    const loose = await p.locator('.blocklyWorkspace .blocklyDraggable').filter({ hasText: 'move' }).last().boundingBox()
    await drag(loose, hat.x + 10, hat.y + hat.height + 8)
    const code = await state(p, 's => s.project.scripts.at(-1).code')
    t('dragging a block writes C++', /void start\(\) \{\s+\S+.*;/.test(code), code)
    await p.getByRole('button', { name: 'New shader' }).click()
    if (await p.locator('dialog[open]').count()) await answer(p)
    await p.waitForTimeout(700)
    t('a new shader compiles', !(await p.locator('.mistake').count()), await bad(p))
  },
  async exporting(p, t, browser) {
    await p.locator('.cards button', { hasText: 'Crash Lab' }).click()
    await until(p, PAUSED)
    await p.locator('.menu > button').click()
    const [file] = await Promise.all([p.waitForEvent('download'), p.locator('[role=menu] button', { hasText: 'website' }).click()])
    const zip = unzipSync(readFileSync(await file.path()))
    t('the zip holds page, engine and game', ['index.html', 'game.json', 'engine/zino.wasm', 'engine/zino.js'].every((f) => zip[f]), Object.keys(zip))
    const site = await serve((f) => zip[f] && Buffer.from(zip[f])), q = await browser.newPage({ viewport: { width: 480, height: 300 } }), errors = []
    q.on('console', (m) => m.type() === 'error' && errors.push(m.text()))
    q.on('pageerror', (e) => errors.push(e.message))
    await q.goto(site.url)
    await q.locator('#start').click({ timeout: 40000 })
    await q.waitForTimeout(4000)
    t('the exported game starts on its own page', !errors.length && !(await q.locator('#cover').count()), errors)
    await q.close()
    site.close()
  },
}
for (const name of ['Coin Island', 'Dune Racer', 'Crash Lab', 'Neon Climb'])
  parts[name] = async (p, t) => {
    await p.locator('.cards button', { hasText: name }).click()
    await until(p, '(s) => s.projectId')
    await p.getByRole('button', { name: 'Play', exact: true }).click()
    await until(p, "(s, z) => z.host.command('state').time > 1.5")
    t('plays without errors', !(await bad(p)).length, await bad(p))
    const px = await p.evaluate(() => new Promise((done) => requestAnimationFrame(() => {
      const c = document.createElement('canvas'), x = c.getContext('2d')
      c.width = 32; c.height = 20
      window.zino.host.m._zino_frame(0.016)
      x.drawImage(document.querySelector('.viewport canvas'), 0, 0, 32, 20)
      const d = x.getImageData(0, 0, 32, 20).data, s = new Set()
      for (let i = 0; i < d.length; i += 4) s.add(`${d[i] >> 4},${d[i + 1] >> 4},${d[i + 2] >> 4}`)
      done(s.size)
    })))
    t('draws a varied picture', px > 12, px)
  }

if (!existsSync(join(dist, 'engine/zino.wasm'))) { console.error('Build the Studio first: npm run build'); process.exit(1) }
const site = await serve((f) => existsSync(join(dist, f)) && readFileSync(join(dist, f))), browser = await chromium.launch()
const queue = Object.keys(parts).filter((k) => !only || k === only)
await Promise.all([0, 1, 2].map(async () => {
  for (let name; (name = queue.shift());) {
    const context = await browser.newContext({ viewport: name === 'code' ? { width: 1700, height: 620 } : { width: 920, height: 420 } }), page = await context.newPage()
    page.on('pageerror', (e) => check(name, 'no script errors', false, e.stack))
    page.on('console', (m) => m.type() === 'error' && check(name, 'no console errors', false, m.text()))
    try {
      await page.goto(site.url)
      await page.evaluate(() => localStorage.setItem('zino.quality', '0')).catch(() => {})
      await until(page, '(s) => s.ready')
      await parts[name](page, (what, ok, more) => check(name, what, ok, more), browser)
    } catch (e) { check(name, 'finishes', false, e.message) }
    await context.close()
  }
}))
await browser.close()
site.close()
console.log(failed ? `${failed} failed` : 'All browser checks passed')
process.exit(failed ? 1 : 0)
