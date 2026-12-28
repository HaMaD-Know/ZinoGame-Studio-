/** Getting things in and out: imports, project files and finished web games. */
import type { Asset, Project } from './types'
import { edit, host, openProject, toast, uid, useStudio } from './store'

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
  return { name: String(p.name ?? 'Game'), startScene: String(p.startScene ?? p.scenes[0].id), scenes: p.scenes.map((s) => ({ ...s, name: s.name ?? s.id, env: s.env ?? {} })), scripts: p.scripts ?? [], assets: p.assets ?? [], shaders: p.shaders ?? [], settings: p.settings ?? {} }
}

interface Claude { use(name: string): Promise<{ save(o: { filename: string; data: Blob }): Promise<unknown> } | null> }
const claude = (globalThis as { claude?: Claude }).claude
const saver = claude?.use('downloads').catch(() => null)  // asked for early, because the answer can take a moment
/** Inside Claude, files are saved through the page's own download service; elsewhere with an ordinary link. */
export async function download(filename: string, data: Blob) {
  if (saver) {
    const d = await Promise.race([saver, new Promise<null>((r) => setTimeout(() => r(null), 5000))])
    if (!d) return toast('Downloads are not available in this view')
    // Claude only saves well-known kinds of file, and a project is JSON inside
    try { await d.save({ filename: filename.replace(/\.zino$/, '.zino.json'), data }) }
    catch (e) { if ((e as { code?: string }).code !== 'declined') toast('The file could not be saved') }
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
  h.m._zino_frame(0.0005)  // the drawing is only readable in the same task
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
/** A folder with the engine, the game and one page. Any web host can serve it. */
export async function exportWeb() {
  const p = useStudio.getState().project
  toast('Packing your game…')
  const { zipSync, strToU8 } = await import('fflate')
  const get = async (u: string) => { const r = await fetch(u); if (!r.ok) throw new Error(u); return new Uint8Array(await r.arrayBuffer()) }
  try {
    const [js, wasm, player, page] = await Promise.all([get('engine/zino.js'), get('engine/zino.wasm'), get('player/player.js'), get('player/index.html')])
    const html = new TextDecoder().decode(page).replaceAll('%NAME%', p.name.replace(/[&<>"]/g, (c) => `&#${c.charCodeAt(0)};`))
    const zip = zipSync({ 'index.html': strToU8(html), 'player.js': player, 'engine/zino.js': js, 'engine/zino.wasm': wasm, 'game.json': strToU8(JSON.stringify({ ...p, scripts: p.scripts.map(({ blocks: _, ...s }) => s) })) }, { level: 6 })
    await download(fileName(p) + '.zip', new Blob([zip as BlobPart], { type: 'application/zip' }))
  } catch { toast('The engine files could not be loaded. Try again.') }
}
