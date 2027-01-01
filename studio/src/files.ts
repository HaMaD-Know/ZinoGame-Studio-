/** Getting things in and out: imports, project files and finished web games. */
import type { AppOptions } from './apps'
import type { SignKey } from './apk'
import { recall, remember } from './db'
import { exported, pc } from './pc'
import { shell } from './shell'
import type { Shell } from './shells'
import type { Asset, Project } from './types'
import { edit, host, openProject, toast, uid, showScreens, useStudio } from './store'

const readUrl = (f: Blob) => new Promise<string>((ok, no) => { const r = new FileReader(); r.onload = () => ok(r.result as string); r.onerror = () => no(r.error); r.readAsDataURL(f) })
/** Large pictures are scaled down: 2048 pixels is plenty for a texture and keeps projects small. */
async function picture(f: File): Promise<string> {
  const b = await createImageBitmap(f), k = Math.min(1, 2048 / Math.max(b.width, b.height))
  if (k === 1 && /png|jpe?g/.test(f.type)) return readUrl(f)
  const c = document.createElement('canvas')
  c.width = Math.round(b.width * k)
  c.height = Math.round(b.height * k)
  c.getContext('2d')!.drawImage(b, 0, 0, c.width, c.height)
  return c.toDataURL(/png|webp/.test(f.type) ? 'image/png' : 'image/jpeg', 0.9)
}
export async function importFiles(files: File[]) {
  const added: Asset[] = []
  for (const f of files) {
    const ext = f.name.split('.').pop()!.toLowerCase(), name = f.name.replace(/\.[^.]+$/, ''), id = uid()
    try {
      if (ext === 'zino' || ext === 'json') { openProject(checkProject(JSON.parse(await f.text()))); return }
      if (ext === 'glb') {
        host!.addAsset(id, 'model', new Uint8Array(await f.arrayBuffer()))
        const m = host!.command<{ size?: [number, number, number]; anims?: string[] }>('model', { id })
        host!.command('forget', { id })
        if (!m?.size) throw new Error('this 3D model could not be read')
        added.push({ id, name, type: 'model', data: await readUrl(f), anims: m.anims, size: m.size })
      } else if (/^(png|jpe?g|webp)$/.test(ext)) added.push({ id, name, type: 'image', data: await picture(f) })
      else if (/^(mp3|wav|ogg|m4a)$/.test(ext)) added.push({ id, name, type: 'sound', data: await readUrl(f) })
      else throw new Error('this kind of file is not supported')
    } catch (e) { toast(`${f.name}: ${(e as Error).message}`) }
  }
  if (!added.length) return
  edit('', (p) => ({ ...p, assets: [...p.assets, ...added] }))
  toast(added.length === 1 ? `Imported ${added[0].name}` : `Imported ${added.length} files`)
}
/** Projects from disk or elsewhere are checked before they replace anything. */
export function checkProject(p: Partial<Project>): Project {
  if (!p || typeof p !== 'object' || !Array.isArray(p.scenes) || !p.scenes.length || p.scenes.some((s) => !s?.id || !Array.isArray(s.objects))) throw new Error('This is not a Zino project')
  return { name: String(p.name ?? 'Game'), startScene: String(p.startScene ?? p.scenes[0].id), scenes: p.scenes.map((s) => ({ ...s, name: s.name ?? s.id, env: s.env ?? {} })), scripts: p.scripts ?? [], assets: p.assets ?? [], shaders: p.shaders ?? [], ...(Array.isArray(p.screens) && { screens: p.screens.map((s) => ({ ...s, items: s.items ?? [] })) }), settings: p.settings ?? {} }
}

interface Claude { use(name: string): Promise<{ save(o: { filename: string; data: Blob }): Promise<unknown> } | null> }
const claude = (globalThis as { claude?: Claude }).claude
const saver = claude?.use('downloads').catch(() => null)  // asked for early, because the answer can take a moment
/** Inside Claude, files are saved through the page's own download service; elsewhere with an ordinary link. */
export async function download(filename: string, data: Blob) {
  if (pc?.dialogs) {
    try { const to = await exported(filename, data); if (to) toast('Saved: ' + to) } catch (e) { toast((e as Error).message) }
    return
  }
  if (shell) return shell.save(filename, (await readUrl(data)).split(',')[1])
  if (saver) {
    const d = await Promise.race([saver, new Promise<null>((r) => setTimeout(() => r(null), 5000))])
    if (!d) return toast('Downloads are not available in this view')
    // Claude only saves well-known kinds of file, and a project is JSON inside
    try { await d.save({ filename: filename.replace(/\.zino$/, '.zino.json'), data }) } catch (e) {
      if ((e as { code?: string }).code === 'declined') return
      if (!/\.(exe|apk|ipa)$/.test(filename)) return toast('The file could not be saved')
      // programs may only leave Claude inside a zip
      try { await d.save({ filename: filename.replace(/\.\w+$/, '') + ' ' + filename.split('.').pop() + '.zip', data: await pack({ [filename]: new Uint8Array(await data.arrayBuffer()) }) }) }
      catch (e2) { if ((e2 as { code?: string }).code !== 'declined') toast('The file could not be saved') }
    }
    return
  }
  const a = document.createElement('a')
  a.href = URL.createObjectURL(data)
  a.download = filename
  a.click()
  setTimeout(() => URL.revokeObjectURL(a.href), 10000)
}
/** What the engine shows right now, at full size. */
export async function savePicture() {
  const h = host!
  h.command('photo')
  h.still()  // the drawing is only readable in the same task
  const c = document.createElement('canvas')
  c.width = h.canvas.width
  c.height = h.canvas.height
  c.getContext('2d')!.drawImage(h.canvas, 0, 0)
  const data = await new Promise<Blob | null>((ok) => c.toBlob(ok, 'image/png'))
  if (!data) throw new Error('empty')
  await download(fileName(useStudio.getState().project) + '.png', data)
}
const fileName = (p: Project) => p.name.replace(/[^\p{L}\p{N} _-]+/gu, '').trim() || 'game'
export function exportProject() { const p = useStudio.getState().project; return download(fileName(p) + '.zino', new Blob([JSON.stringify(p)], { type: 'application/json' })) }
/** The finished game as a website: engine, game, one page, and what browsers need to install it. */
async function website(icon: Blob | HTMLCanvasElement) {
  const p = useStudio.getState().project, { strToU8 } = await import('fflate'), { offlineFiles } = await import('./apps')
  const get = async (u: string) => { const r = await fetch(u); if (!r.ok) throw new Error('The engine files could not be loaded. Try again.'); return new Uint8Array(await r.arrayBuffer()) }
  const [js, wasm, player, page] = await Promise.all(['engine/zino.js', 'engine/zino.wasm', 'player/player.js', 'player/index.html'].map(get))
  const { app, ...rest } = p.settings, settings = { ...rest, ...(app ? { orientation: app.orientation } : {}) }
  const files: Record<string, Uint8Array> = {
    'index.html': strToU8(new TextDecoder().decode(page).replaceAll('%NAME%', p.name.replace(/[&<>"]/g, (c) => `&#${c.charCodeAt(0)};`))),
    'player.js': player, 'engine/zino.js': js, 'engine/zino.wasm': wasm, 'game.json': strToU8(JSON.stringify({ ...p, settings, scripts: p.scripts.map(({ blocks: _, ...s }) => s) })),
    'icon-192.png': await square(icon, 192), 'icon-512.png': await square(icon, 512),
  }
  for (const [k, v] of Object.entries(offlineFiles(Object.keys(files).filter((k) => k !== 'index.html'), p.name, Date.now().toString(36), p.settings.app?.orientation))) files[k] = strToU8(v)
  return files
}
/** The middle of a picture as a square PNG without see-through parts, which the App Store does not take. */
async function squareCanvas(from: Blob | HTMLCanvasElement, size: number) {
  const b = from instanceof Blob ? await createImageBitmap(from) : from, c = document.createElement('canvas'), k = Math.max(size / b.width, size / b.height), x = c.getContext('2d', { alpha: false })!
  c.width = c.height = size
  x.fillStyle = '#1d1622'
  x.fillRect(0, 0, size, size)
  x.imageSmoothingQuality = 'high'
  x.drawImage(b, (size - b.width * k) / 2, (size - b.height * k) / 2, b.width * k, b.height * k)
  return c
}
async function square(from: Blob | HTMLCanvasElement, size: number) {
  const c = await squareCanvas(from, size)
  return new Uint8Array(await (await new Promise<Blob>((ok, no) => c.toBlob((d) => (d ? ok(d) : no(new Error('empty picture'))), 'image/png'))).arrayBuffer())
}
/** The 3D view without grid, handles and outlines. */
export function cleanView() {
  const h = host!, c = document.createElement('canvas')
  h.command('screens', { show: '' })
  h.command('clean', { on: true })
  for (let i = 0; i < 4; i++) h.still()  // the drawing is only readable in the same task
  c.width = h.canvas.width
  c.height = h.canvas.height
  c.getContext('2d')!.drawImage(h.canvas, 0, 0)
  h.command('clean', { on: false })
  showScreens()
  return c
}
const iconOf = async (p: Project) => (p.settings.app?.icon ? await (await fetch(p.settings.app.icon)).blob() : cleanView())
const pack = async (files: Record<string, Uint8Array>) => new Blob([(await import('fflate')).zipSync(files, { level: 6 }) as BlobPart], { type: 'application/zip' })
export type ExportKind = 'web' | 'windows' | 'android' | 'ios' | 'stores'
const shellOf = async (name: string) => { const r = await fetch(`shells/${name}.json`); if (!r.ok) throw new Error('The program for this kind of export could not be loaded. Try again.'); return (await r.json()) as Shell }
/** Every Android update has to carry the same signature, so each App ID keeps its key on this device. */
export const signKey = (id: string) => recall<SignKey | null>('sign.' + id, null)
export const saveSignKey = (id: string) => download(`${id} signing key.json`, new Blob([JSON.stringify(signKey(id))], { type: 'application/json' }))
export async function openSignKey(id: string, f: File) {
  const k = await f.text().then(JSON.parse).catch(() => null)
  const { isKey } = await import('./apk')
  if (!isKey(k)) throw new Error('This is not a signing key saved by the Studio')
  remember('sign.' + id, { key: k.key, cert: k.cert })
}
/** The finished game in the form people want: a website, a Windows program, an app, or projects for the stores. */
export async function exportGame(kind: ExportKind, o: AppOptions) {
  const p = useStudio.getState().project, name = fileName(p), icon = await iconOf(p)
  toast('Packing your game…')
  if (kind === 'web') return download(name + '.zip', await pack(await website(icon)))
  if (kind === 'windows') {
    const [{ windowsGame }, shell] = await Promise.all([import('./shells'), shellOf('windows')])
    const sizes = new Map<number, Uint8ClampedArray>()
    for (const { size } of shell.icons!) sizes.set(size, (await squareCanvas(icon, size)).getContext('2d')!.getImageData(0, 0, size, size).data)
    const project = { ...p, scripts: p.scripts.map(({ blocks: _, ...s }) => s) }
    return download(name + '.exe', new Blob([windowsGame(shell, JSON.stringify(project), o, (n) => sizes.get(n)!) as BlobPart], { type: 'application/vnd.microsoft.portable-executable' }))
  }
  const game = await website(icon)
  delete game['sw.js']  // an app already has everything on the device
  delete game['manifest.json']
  game['index.html'] = new TextEncoder().encode(new TextDecoder().decode(game['index.html']).replace(/<link rel="manifest".*\n/, ''))
  if (kind === 'android') {
    const [{ androidApp, newKey }, shell] = await Promise.all([import('./apk'), shellOf('android')])
    const key = signKey(o.id) ?? (await newKey(o.name))
    remember('sign.' + o.id, key)
    return download(name + '.apk', new Blob([(await androidApp(shell, game, await square(icon, 432), o, key)) as BlobPart], { type: 'application/vnd.android.package-archive' }))
  }
  if (kind === 'ios') {
    const [{ iphoneApp, IOS_ICONS }, shell] = await Promise.all([import('./ipa'), shellOf('ios')]), icons: Record<string, Uint8Array> = {}
    for (const [file, size] of Object.entries(IOS_ICONS)) icons[file] = await square(icon, size)
    return download(name + '.ipa', new Blob([iphoneApp(shell, game, icons, o) as BlobPart], { type: 'application/octet-stream' }))
  }
  const [{ appFiles }, { TEMPLATES }] = await Promise.all([import('./apps'), import('./templates')])
  await download(name + ' app.zip', await pack(appFiles(TEMPLATES, game, { app: await square(icon, 1024), front: await square(icon, 432) }, o)))
}
