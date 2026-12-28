/** Uses the built Studio in a real browser. Run `npm run build` first, then `npm run test:browser` (needs Playwright with Chromium).
 *  Parts run side by side, each in its own browser context, on a small window because test machines rarely have a GPU. */
import { createServer } from 'node:http'
import { existsSync, readFileSync, writeFileSync } from 'node:fs'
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
  async roads(p, t) {
    await p.getByRole('button', { name: 'New game' }).click()
    await answer(p, 'Road game')
    await until(p, PAUSED)
    for (const item of ['Race track', 'Street lamps', 'Arcade car']) {
      await p.getByRole('button', { name: 'Add', exact: true }).click()
      await p.locator('.add button', { hasText: new RegExp(`^${item}$`) }).click()
    }
    const last = "s.project.scenes[0].objects.find(o => o.road)"
    await state(p, `(s, z) => z.store.setState({ selected: [${last}.id] })`)
    const box = p.locator('.field.tall textarea').first()
    await box.fill('-50, 1, 45\n10, 1, 48, 16\n52, 1, 30\n0, 1, -40')
    await box.blur()
    t('points can be typed', await state(p, `s => { const q = ${last}.road.points; return q.length === 4 && q[1][3] === 16 && q[3][2] === -40 }`))
    await state(p, '(s, z) => { z.host.running = true }')
    await p.getByRole('button', { name: 'Play', exact: true }).click()
    await until(p, "(s, z) => z.host.command('state').time > 1.5")
    t('it plays without errors', !(await bad(p)).length, await bad(p))
  },
  async animation(p, t) {
    await p.getByRole('button', { name: 'New game' }).click()
    await answer(p, 'Moving things')
    await until(p, PAUSED)
    const obj = (f) => state(p, `(s) => { const o = s.project.scenes[0].objects.find((o) => o.name === 'Crate'); return (${f})(o) }`)
    await state(p, "(s, z) => { const c = s.project.scenes[0], o = { id: 900, name: 'Crate', shape: 'cube', pos: [0, 6, 0], clips: undefined }; z.store.setState({ selected: [900], project: { ...s.project, scenes: [{ ...c, objects: [...c.objects, o] }] } }) }")
    await p.locator('.inspector button', { hasText: /^New$/ }).click()
    await state(p, "(s, z) => { z.host.command('focus', { ids: [900] }); z.host.running = true }")
    const lane = async (time, y = 0) => { const r = await p.locator('.inner .ruler').boundingBox(); return [r.x + 14 + ((r.width - 28) * time) / 2, r.y + 12 + y] }
    await until(p, `(s, z) => Math.abs(z.host.canvas.height - z.host.canvas.clientHeight * devicePixelRatio) < 2 && z.host.command('state').time !== undefined`)
    await p.waitForTimeout(1500)
    await p.mouse.click(...await lane(1))
    const v = await p.locator('#zino-view').boundingBox()
    await p.mouse.move(v.x + v.width / 2, v.y + v.height / 2 - 14)
    await p.mouse.down()
    for (const x of [30, 60, 90]) await p.mouse.move(v.x + v.width / 2 + x, v.y + v.height / 2 - 14)
    await p.mouse.up()
    await until(p, "(s) => s.project.scenes[0].objects.some((o) => o.clips?.[0].tracks.length)", 6000).catch(() => {})
    await state(p, '(s, z) => { z.host.running = false }')
    const keys = await obj('(o) => o.clips[0].tracks.map((k) => [k.prop, k.keys.map((q) => q.t)])')
    t('dragging makes a key under the playhead', JSON.stringify(keys) === '[["pos",[0,1]]]', keys)
    t('the object itself stays where it was', JSON.stringify(await obj('(o) => o.pos')) === '[0,6,0]')
    const key = await p.locator('.key').nth(1).boundingBox()
    await p.mouse.move(key.x + 13, key.y + 14)
    await p.mouse.down()
    await p.mouse.move(...await lane(1.5, 30), { steps: 4 })
    await p.mouse.up()
    t('a key can be dragged to another time', (await obj('(o) => o.clips[0].tracks[0].keys[1].t')) === 1.5, await obj('(o) => o.clips[0].tracks[0].keys'))
    await p.locator('#key-ease').selectOption('bounce')
    await p.locator('#key-y').fill('3')
    await p.keyboard.press('Enter')
    t('values and easing can be typed', JSON.stringify(await obj('(o) => [o.clips[0].tracks[0].keys[1].v[1], o.clips[0].tracks[0].keys[1].ease]')) === '[3,"bounce"]')
    await p.locator('#anim').selectOption('Animation')
    await state(p, '(s, z) => { z.host.running = true }')
    await p.getByRole('button', { name: 'Play', exact: true }).click()
    await until(p, "(s, z) => z.host.command('state').time > 2.5")
    const y = await state(p, "(s, z) => z.host.command('object', { id: 900 })?.pos[1]")
    t('it plays in the game', Math.abs(y - 9) < 0.01, y)
    await p.getByRole('button', { name: 'Stop', exact: true }).click()
    await state(p, "(s, z) => { z.host.running = false; const o = s.project.scenes[0].objects.find((o) => o.shape === 'bot'); z.store.setState({ selected: [o.id] }) }")
    await p.locator('#ready-clip').selectOption('Punch')
    const bot = () => state(p, "(s) => s.project.scenes[0].objects.find((o) => o.shape === 'bot').clips[0].tracks.find((k) => k.bone === 'Head')?.keys.length ?? 0")
    await p.locator('#track-who').selectOption('bone:Head')
    await p.getByRole('button', { name: 'Add key here' }).click()
    t('limbs of a bot get keys', (await bot()) === 1 && (await state(p, '(s) => s.tool')) === 'rotate', await bot())
    await p.keyboard.press('Control+z')
    t('undo takes the key away again', (await bot()) === 0)
  },
  async photo(p, t) {
    await p.locator('.cards button', { hasText: 'Crash Lab' }).click()
    await until(p, PAUSED)
    await state(p, '(s, z) => z.store.setState({ selected: [], quality: 2 })')
    await p.locator('.inspector summary, .inspector h3, .inspector button', { hasText: /^Picture$/ }).first().click()
    if (!(await p.locator('#env-rays').isVisible())) await p.locator('.inspector summary, .inspector h3, .inspector button', { hasText: /^Picture$/ }).first().click()
    await p.locator('#env-rays').click()
    t('ray tracing is a setting of the scene', (await state(p, 's => s.project.scenes[0].env.rays')) === true)
    const r = await state(p, "(s, z) => { for (let i = 0; i < 3; i++) z.host.m._zino_frame(0.02); return z.host.command('state').rays }")
    t('rays see the scene', r > 100, r)
    await p.getByRole('button', { name: 'Photo mode' }).click()
    await p.locator('.photo').getByRole('button', { name: 'Quick' }).click()
    const photo = await state(p, "(s, z) => { let n = 0; for (let i = 0; i < 40 && n < 1; i++) { z.host.m._zino_frame(0.02); n = z.host.command('state').photo } return n }")
    t('light paths fill the whole picture', photo >= 1, photo)
    const [file] = await Promise.all([p.waitForEvent('download'), p.locator('.photo button', { hasText: 'Save picture' }).click()])
    const png = readFileSync(await file.path())
    t('the photo is saved as a picture', /\.png$/.test(file.suggestedFilename()) && png.length > 30000, png.length)
    if (process.env.PHOTO) writeFileSync(process.env.PHOTO, png)
    await p.locator('.photo').getByRole('button', { name: 'Close' }).click()
    t('closing goes back to editing', (await state(p, "(s, z) => z.host.command('state').photoOf")) === 0 && (await p.locator('.tools').count()) === 1)
    t('nothing went wrong', !(await bad(p)).length, await bad(p))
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
    const kept = await q.evaluate(async () => { await navigator.serviceWorker.ready; const c = await caches.open((await caches.keys())[0]); return (await c.keys()).length })
    site.close()
    await q.reload()
    await q.locator('#start').click({ timeout: 40000 })
    t('it starts again without internet', kept > 6 && !errors.length, [kept, errors])
    await q.close()
  },
  async apps(p, t, browser) {
    await p.locator('.cards button', { hasText: 'Crash Lab' }).click()
    await until(p, PAUSED)
    await p.locator('.menu > button').click()
    await p.locator('[role=menu] button', { hasText: 'app' }).click()
    await p.locator('#app-id').fill('Crash Lab')
    t('a wrong app ID is pointed out', await p.getByRole('button', { name: 'Save app projects' }).isDisabled())
    await p.locator('#app-id').fill('com.testing.crashlab')
    const [file] = await Promise.all([p.waitForEvent('download'), p.getByRole('button', { name: 'Save app projects' }).click()])
    const zip = unzipSync(readFileSync(await file.path())), text = (f) => new TextDecoder().decode(zip[f] ?? new Uint8Array())
    if (process.env.APP) writeFileSync(process.env.APP, readFileSync(await file.path()))
    t('the zip holds both projects and the game', ['README.md', '.github/workflows/apps.yml', 'android/app/build.gradle', 'ios/Game.xcodeproj/project.pbxproj', 'ios/Game/Game.swift', 'game/index.html', 'game/engine/zino.wasm', 'game/game.json'].every((f) => zip[f]), Object.keys(zip))
    t('name and ID are filled in', text('android/app/build.gradle').includes("applicationId 'com.testing.crashlab'") && text('ios/Game.xcodeproj/project.pbxproj').includes('PRODUCT_BUNDLE_IDENTIFIER = com.testing.crashlab;') && !Object.keys(zip).some((f) => !/^game|png$/.test(f) && /%[A-Z_]+%/.test(text(f))))
    // run the page the way the apps do, with their bridge in place
    const site = await serve((f) => zip['game/' + f] && Buffer.from(zip['game/' + f])), q = await browser.newPage({ viewport: { width: 480, height: 300 } }), errors = []
    q.on('console', (m) => m.type() === 'error' && errors.push(m.text()))
    q.on('pageerror', (e) => errors.push(e.message))
    await q.addInitScript(() => { window.zinoApp = { kept: () => '{"best":7}', keep: (s) => { window.keptNow = s }, save() {} } })
    await q.goto(site.url)
    await q.locator('#start').click({ timeout: 40000 })
    await q.waitForTimeout(2000)
    t('the game inside starts', !errors.length && !(await q.locator('#cover').count()), errors)
    await q.close()
    site.close()
  },
}
for (const name of ['800 Rush', 'Coin Island', 'Dune Racer', 'Crash Lab', 'Neon Climb'])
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
