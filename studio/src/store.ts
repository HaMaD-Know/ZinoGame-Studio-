/** The document, undo history and everything the interface shows. Changes to the document flow to the engine from here. */
import { freeName, uid } from './ready'
import { create } from 'zustand'
import type { ApiFn, Asset, LogLine, Obj, Problem, Project, Scene, Script, V3 } from './types'
import type { NewObj, Item } from './catalog'
import { blockScript } from './catalog'
import { dataBytes, type EngineEvent, type Host } from './host'
import { recall, remember, saveProject } from './db'
import { Online } from './online'
import { run } from './pc'

export type Tool = 'select' | 'move' | 'rotate' | 'scale' | 'sculpt'
export type Panel = 'objects' | 'add' | 'inspect' | 'code' | 'console' | 'timeline' | null
interface Snap { project: Project; sceneId: string; selected: number[] }
export interface State {
  project: Project
  projectId: string
  sceneId: string
  selected: number[]
  past: Snap[]
  future: Snap[]
  live: Record<number, { pos: V3; rot: V3; scale: V3 }>
  view: 'world' | 'code' | 'ui'
  screenId: string  // the screen in the UI tab
  picked: string[]  // its selected items
  file: string  // open script or shader
  tool: Tool
  snap: boolean
  grid: boolean
  brush: { mode: number; size: number; power: number }
  playing: boolean
  paused: boolean
  logs: LogLine[]
  problems: Record<string, Problem[]>
  api: ApiFn[]
  names: Record<string, string[]>
  quality: number
  ready: boolean
  failure: string
  saved: 'saved' | 'saving' | 'temporary' | 'failed'
  toast: { text: string; n: number } | null
  panel: Panel
  jump: { file: string; line: number; n: number } | null
  photo: boolean
}
export const emptyProject = (): Project => ({ name: 'My game', startScene: 'main', scenes: [{ id: 'main', name: 'Main', env: {}, objects: [] }], scripts: [], assets: [], shaders: [], settings: {} })

export const useStudio = create<State>(() => ({
  project: emptyProject(), projectId: '', sceneId: 'main', selected: [], past: [], future: [], live: {}, view: 'world', screenId: '', picked: [], file: '', tool: 'move', snap: recall('snap', false), grid: true,
  brush: { mode: 0, size: 8, power: 0.5 }, playing: false, paused: false, logs: [], problems: {}, api: [], names: {}, quality: 1, ready: false, failure: '', saved: 'saved', toast: null, panel: null, jump: null, photo: false,
}))
const get = useStudio.getState, set = useStudio.setState
export const sceneOf = (s: { project: Project; sceneId: string }): Scene => s.project.scenes.find((c) => c.id === s.sceneId) ?? s.project.scenes[0]
export const scene = () => sceneOf(get())
export const screenOf = (s: { project: Project; screenId: string }) => s.project.screens?.find((k) => k.id === s.screenId) ?? s.project.screens?.[0]
export const objectsById = (s: Scene) => new Map(s.objects.map((o) => [o.id, o]))
let toastN = 0
export const toast = (text: string) => { const n = ++toastN; set({ toast: { text, n } }); setTimeout(() => { if (get().toast?.n === n) set({ toast: null }) }, 3200) }

// ------------------------------------------------------------------ engine link
export let host: Host | undefined
/** The timeline listens in: while it is open, moving things makes keys instead of moving them for good. */
export const hooks: { transform?: (e: EngineEvent) => boolean; limb?: (bone: string) => void; synced?: () => void } = {}
const sent = new Set<Asset>()
const strip = (p: Project, now: string) => ({ ...p, openScene: now, assets: p.assets.map(({ data: _, ...a }) => a), scripts: p.scripts.map(({ blocks: _, ...s }) => s) })
function sendAssets(p: Project) {
  for (const a of sent) if (!p.assets.includes(a)) { host!.command('forget', { id: a.id }); sent.delete(a) }
  for (const a of p.assets) {
    if (sent.has(a)) continue
    sent.add(a)
    const bytes = dataBytes(a.data)
    if (a.type === 'sound') void host!.addSound(a.name, bytes.buffer as ArrayBuffer).catch(() => log('error', `The sound ${a.name} could not be read`))
    else host!.addAsset(a.id, a.type, bytes)
  }
}
/** Gives the engine the whole project again. */
export function syncAll() {
  if (!host) return
  const s = get()
  set({ problems: {} })
  sendAssets(s.project)
  host.load(strip(s.project, s.sceneId))
  host.command('select', { ids: s.selected })
  hooks.synced?.()
}
export function connect(h: Host) {
  host = h
  online = new Online(h, () => get().project, h.canvas.parentElement!)
  h.onEvents = onEvents
  const names = h.command<Record<string, string[]>>('names') ?? {}
  set({ api: JSON.parse(h.api()), names })
  h.command('saved', { values: recall('saves', {}) })
  useStudio.subscribe((s, old) => {
    if (s.selected !== old.selected) h.command('select', { ids: s.selected })
    if (s.tool !== old.tool) h.command('tool', { tool: s.tool })
    if (s.snap !== old.snap) { h.command('options', { snap: s.snap }); remember('snap', s.snap) }
    if (s.grid !== old.grid) h.command('options', { grid: s.grid })
    if (s.brush !== old.brush) h.command('options', { brush: s.brush.mode, brushSize: s.brush.size, brushPower: s.brush.power })
    if (s.quality !== old.quality) { h.quality(s.quality); remember('quality', s.quality) }
    if (s.project.screens !== old.project.screens || s.view !== old.view || s.screenId !== old.screenId || s.playing !== old.playing || s.projectId !== old.projectId) showScreens(s.project.screens !== old.project.screens)
    if (s.project !== old.project || s.sceneId !== old.sceneId) diff(s, old)
  })
  h.command('options', { snap: get().snap })
  syncAll()
}
/** The engine draws the screen that is open in the UI tab over the scene, without the editor's own lines. */
export function showScreens(changed = false, replay = false) {
  const s = get(), on = s.view === 'ui' && !s.playing
  host?.command('screens', { ...(changed && !s.playing && { screens: s.project.screens ?? [] }), show: on ? screenOf(s)?.id ?? '' : '', replay })
  host?.command('clean', { on })
}
let quiet = false  // set while storing a change that came from the engine itself
function diff(s: State, old: State) {
  if (!host || quiet) return
  if (s.projectId !== old.projectId || s.sceneId !== old.sceneId) return void queueMicrotask(syncAll)
  if (s.project.assets !== old.project.assets) sendAssets(s.project)
  if (s.project.shaders !== old.project.shaders || s.project.scenes.length !== old.project.scenes.length) return void queueMicrotask(syncAll)
  const a = sceneOf(old), b = sceneOf(s)
  if (a === b) return
  if (a.env !== b.env) host.command('env', { env: b.env })
  if (a.objects === b.objects) return
  const was = objectsById(a), now = objectsById(b)
  const gone = [...was.keys()].filter((id) => !now.has(id)), changed = b.objects.filter((o) => was.get(o.id) !== o)
  if (gone.length) host.command('remove', { ids: gone })
  if (changed.length) host.command('objects', { items: changed })
}
let logN = 0
const pendingLogs: LogLine[] = []
export function log(kind: LogLine['kind'], text: string, script?: string, line?: number) {
  if (!pendingLogs.length) setTimeout(() => { const add = pendingLogs.splice(0); set((s) => ({ logs: [...s.logs, ...add].slice(-300) })) }, 60)
  if (pendingLogs.length < 400) pendingLogs.push({ kind, text, script, line, n: ++logN })
}
let online: Online | undefined
function onEvents(list: EngineEvent[]) {
  for (const e of list) {
    if (online?.handle(e)) continue
    switch (e.type) {
      case 'log': log(e.kind === 'print' ? 'info' : e.kind, e.text, e.script, e.line); break
      case 'scriptError': set((s) => ({ problems: { ...s.problems, [e.script]: [...(s.problems[e.script] ?? []), { line: e.line, col: e.col, text: e.text }] } })); break
      case 'shader': if (e.error) log('error', `Shader ${get().project.shaders.find((k) => k.id === e.id)?.name ?? ''}: ${e.error}`); break
      case 'save': remember('saves', { ...recall('saves', {}), [e.key]: e.value }); break
      case 'select': set((s) => ({ selected: !e.id ? (e.add ? s.selected : []) : e.add ? (s.selected.includes(e.id) ? s.selected.filter((i) => i !== e.id) : [...s.selected, e.id]) : [e.id] })); break
      case 'sculpt': fromEngine('Sculpt', (o) => (o.id === e.id ? { ...o, terrain: { ...o.terrain, sculpt: e.data } } : o)); break
      case 'limb': hooks.limb?.(e.bone); break
      case 'bend': hooks.transform?.(e); break
      case 'transform': {
        if (hooks.transform?.(e)) break
        const m = new Map<number, { pos: V3; rot: V3; scale: V3 }>(e.items.map((i: any) => [i.id, { pos: i.pos.map(tidy), rot: i.rot.map(tidy), scale: i.scale.map(tidy) }]))
        if (!e.final) set({ live: Object.fromEntries(m) })
        else { fromEngine('Move', (o) => (m.has(o.id) ? { ...o, ...m.get(o.id)! } : o)); set({ live: {} }) }
      }
    }
  }
}
const tidy = (v: number) => +v.toFixed(4)
function fromEngine(label: string, f: (o: Obj) => Obj) { quiet = true; try { editObjects(label, f) } finally { quiet = false } }

// ------------------------------------------------------------------ editing
let lastKey = '', lastTime = 0
/** Every change to the document goes through here, so every change can be undone. Changes with the same key in quick succession become one step. */
export function edit(key: string, f: (p: Project) => Project, also: Partial<State> = {}) {
  const s = get(), project = f(s.project)
  if (project === s.project) return
  const now = performance.now(), merge = key !== '' && key === lastKey && now - lastTime < 900 && s.past.length > 0
  lastKey = key
  lastTime = now
  set({ project, past: merge ? s.past : [...s.past, { project: s.project, sceneId: s.sceneId, selected: s.selected }].slice(-200), future: [], ...also })
  touch()
}
export const editScene = (key: string, f: (s: Scene) => Scene, also?: Partial<State>) => edit(key, (p) => { const c = scene(), n = f(c); return n === c ? p : { ...p, scenes: p.scenes.map((k) => (k === c ? n : k)) } }, also)
export const editObjects = (key: string, f: (o: Obj) => Obj, also?: Partial<State>) => editScene(key, (c) => { let any = false; const objects = c.objects.map((o) => { const n = f(o); any ||= n !== o; return n }); return any ? { ...c, objects } : c }, also)
export const editSelected = (key: string, f: (o: Obj) => Obj) => { const ids = new Set(get().selected); editObjects(key + [...ids], (o) => (ids.has(o.id) ? f(o) : o)) }
export const editScript = (id: string, change: Partial<Script>, key = 'code' + id) => edit(key, (p) => ({ ...p, scripts: p.scripts.map((s) => (s.id === id ? { ...s, ...change } : s)) }))
function travel(from: 'past' | 'future') {
  const s = get(), snap = s[from].at(-1)
  if (!snap || s.playing) return
  const here: Snap = { project: s.project, sceneId: s.sceneId, selected: s.selected }
  const objs = new Set(sceneOf(snap).objects.map((o) => o.id))
  set({ project: snap.project, sceneId: snap.sceneId, selected: s.selected.filter((i) => objs.has(i)).length ? s.selected.filter((i) => objs.has(i)) : snap.selected.filter((i) => objs.has(i)), past: from === 'past' ? s.past.slice(0, -1) : [...s.past, here], future: from === 'future' ? s.future.slice(0, -1) : [...s.future, here] })
  lastKey = ''
  touch()
}
export const undo = () => travel('past')
export const redo = () => travel('future')

/** Puts something from the Add panel in front of the camera. */
export function addItem(item: Item) {
  const c = scene()
  if (item.once === 'player') { const p = c.objects.find((o) => (o.player && o.player.view !== 'none') || (o.car && o.car.drivable !== false)); if (p) toast(`${p.name} is already the player. The first one in the list is used.`) }
  if (item.once === 'terrain' && c.objects.some((o) => o.terrain)) toast('This scene already has ground. Two overlap.')
  const made = item.make(), r = host?.canvas.getBoundingClientRect()
  const pos = made.pos ?? (r && host!.command<{ pos: V3 }>('place', { x: r.width / 2, y: r.height * 0.6, lift: item.lift ?? 0 })?.pos?.map((v) => +v.toFixed(2)) as V3) ?? [0, item.lift ?? 0, 0]
  let scriptId = ''
  let id = c.objects.reduce((m, o) => Math.max(m, o.id), 0) + 1
  const first = id
  edit('', (p) => {
    let scripts = p.scripts
    if (item.script) {
      const known = scripts.find((s) => s.name === item.script!.name)
      scriptId = known?.id ?? uid()
      if (!known) scripts = [...scripts, blockScript(scriptId, item.script.name, item.script.blocks())]
    }
    const objects = [...c.objects], names = new Set(objects.map((o) => o.name))
    const put = (n: NewObj, parent?: number) => {
      const { children, ...rest } = n, me = id++, name = freeName(names, n.name ?? item.name)
      names.add(name)
      objects.push({ ...rest, id: me, name, pos: parent ? n.pos ?? [0, 0, 0] : pos, ...(parent && { parent }), ...(scriptId && !parent && { scripts: [scriptId] }) } as Obj)
      children?.forEach((k) => put(k, me))
    }
    put(made)
    return { ...p, scripts, scenes: p.scenes.map((k) => (k === c ? { ...k, objects } : k)) }
  }, { selected: [first] })
}
const withChildren = (all: Obj[], ids: number[]) => { const s = new Set(ids); for (let n = -1; n !== s.size;) { n = s.size; for (const o of all) if (o.parent && s.has(o.parent)) s.add(o.id) } return s }
export function removeSelected() {
  const gone = withChildren(scene().objects, get().selected)
  if (gone.size) editScene('', (c) => ({ ...c, objects: c.objects.filter((o) => !gone.has(o.id)) }), { selected: [] })
}
let clipboard: Obj[] = []
export function copySelected() { const all = scene().objects, s = withChildren(all, get().selected); clipboard = all.filter((o) => s.has(o.id)); if (clipboard.length) toast(clipboard.length === 1 ? `Copied ${clipboard[0].name}` : `Copied ${clipboard.length} objects`) }
export function paste(list = clipboard, shift = 1) {
  if (!list.length) return
  editScene('', (c) => {
    let id = c.objects.reduce((m, o) => Math.max(m, o.id), 0) + 1
    const map = new Map(list.map((o) => [o.id, id++])), names = new Set(c.objects.map((o) => o.name))
    const added = list.map((o) => {
      const name = freeName(names, o.name)
      names.add(name)
      const parent = o.parent && (map.get(o.parent) ?? (c.objects.some((k) => k.id === o.parent) ? o.parent : undefined))
      return { ...o, id: map.get(o.id)!, name, parent, pos: map.has(o.parent ?? -1) ? o.pos : ([o.pos[0] + shift, o.pos[1], o.pos[2] + shift] as V3) }
    })
    set({ selected: added.filter((o) => !added.some((k) => k.id === o.parent)).map((o) => o.id) })
    return { ...c, objects: [...c.objects, ...added] }
  })
}
export function duplicate() { const all = scene().objects, s = withChildren(all, get().selected); paste(all.filter((o) => s.has(o.id))) }

export function addScript(mode: Script['mode'], name = 'Script', attach: number[] = []) {
  const id = uid(), p = get().project
  const blocks = { blocks: { languageVersion: 0, blocks: [{ type: 'on_start', id: uid(), x: 24, y: 24 }] } }
  const s: Script = mode === 'blocks' ? blockScript(id, freeName(p.scripts.map((k) => k.name), name), blocks) : { id, name: freeName(p.scripts.map((k) => k.name), name), mode, code: '#include "zino.h"\n\nvoid start() {\n  \n}\n\nvoid update(float dt) {\n  \n}\n' }
  const on = new Set(attach)
  edit('', (q) => ({ ...q, scripts: [...q.scripts, s], scenes: q.scenes.map((c) => (c.id === get().sceneId && on.size ? { ...c, objects: c.objects.map((o) => (on.has(o.id) ? { ...o, scripts: [...(o.scripts ?? []), id] } : o)) } : c)) }), { view: 'code', file: id, panel: 'code' })
}
export function removeScript(id: string) {
  edit('', (p) => ({ ...p, scripts: p.scripts.filter((s) => s.id !== id), shaders: p.shaders.filter((s) => s.id !== id), scenes: p.scenes.map((c) => ({ ...c, objects: c.objects.map((o) => (o.scripts?.includes(id) ? { ...o, scripts: o.scripts.filter((k) => k !== id) } : o.mat?.shader === id ? { ...o, mat: { ...o.mat, shader: '' } } : o)) })) }))
  if (get().file === id) set({ file: get().project.scripts[0]?.id ?? '' })
}
export const openFile = (id: string, line?: number) => set({ view: 'code', file: id, panel: 'code', jump: line ? { file: id, line, n: Math.random() } : null })
export function openScene(id: string) { if (!get().playing) set({ sceneId: id, selected: [] }) }

// ------------------------------------------------------------------ playing
export function play() {
  if (!host || get().playing) return
  ;(document.activeElement as HTMLElement | null)?.blur?.()  // or Enter would press Stop instead of a button in the game
  set({ logs: [], problems: {}, playing: true, paused: false, live: {} })
  sendAssets(get().project)
  host.load(strip(get().project, get().sceneId))
  host.events().forEach((e) => onEvents([e]))
  const bad = Object.entries(get().problems)
  for (const [id, list] of bad) log('error', `${get().project.scripts.find((s) => s.id === id)?.name}, line ${list[0].line}: ${list[0].text}`, id, list[0].line)
  if (bad.length) toast(bad.length === 1 ? 'One script has a mistake and will not run' : `${bad.length} scripts have mistakes and will not run`)
  const { music, musicVolume } = get().project.settings
  host.play()
  if (music) host.command('music', { name: music, volume: musicVolume ?? 0.5 })
}
export function stop() {
  if (!host || !get().playing) return
  host.stop()
  online?.reset()
  set({ playing: false, paused: false })
  syncAll()
}
export function pause() { const on = !get().paused; host?.command('pause', { on }); set({ paused: on }) }

// ------------------------------------------------------------------ saving
let timer = 0
function touch() {
  if (get().saved !== 'saving') set({ saved: 'saving' })
  clearTimeout(timer)
  timer = window.setTimeout(() => void saveNow(), 800)
}
export function picture(width = 480): string | undefined {
  if (!host) return
  const s0 = get()
  if (s0.view === 'ui' && !s0.playing) host.command('screens', { show: '' })
  const c = document.createElement('canvas'), k = host.canvas
  c.width = width
  c.height = Math.round((width * 9) / 16)
  host.command('clean', { on: true })
  host.still()  // the drawing is only readable in the same task
  host.command('clean', { on: s0.view === 'ui' && !s0.playing })
  if (s0.view === 'ui') showScreens()
  const scale = Math.max(c.width / k.width, c.height / k.height)
  c.getContext('2d')!.drawImage(k, (c.width - k.width * scale) / 2, (c.height - k.height * scale) / 2, k.width * scale, k.height * scale)
  return c.toDataURL('image/jpeg', 0.8)
}
let thumb: string | undefined
export async function saveNow(withThumb = false) {
  const s = get()
  if (!s.projectId) return
  if (withThumb && !s.playing) thumb = picture() ?? thumb
  try { await saveProject({ id: s.projectId, name: s.project.name, updated: Date.now(), thumb, project: s.project }) }
  catch (e) { set({ saved: 'failed' }); toast((e as Error).message); return }
  const { temporary } = await import('./db')
  if (get().project === s.project) set({ saved: temporary() ? 'temporary' : 'saved' })
}
/** `kept`: it is stored already, so there is nothing to save before the first change. */
export function openProject(p: Project, id = uid(), picture?: string, kept = false) {
  if (get().playing) stop()
  thumb = picture
  const full: Project = { ...emptyProject(), ...p }
  set({ project: full, projectId: id, sceneId: full.scenes.some((c) => c.id === full.startScene) ? full.startScene : full.scenes[0].id, selected: [], past: [], future: [], logs: [], problems: {}, view: 'world', screenId: '', picked: [], file: full.scripts[0]?.id ?? '', panel: null, tool: 'move', saved: 'saved' })
  if (!kept) touch()
  setTimeout(() => host?.command('view', { side: 'home' }), 0)
}
/** The game in a window of its own, drawn straight to the screen. Only on a PC. */
export async function playOutside() {
  if (get().playing) stop()
  const p = get().project
  toast('Opening your game in its own window…')
  try { await run({ ...p, startScene: p.startScene, scripts: p.scripts.map(({ blocks: _, ...s }) => s) }) } catch (e) { toast((e as Error).message) }
}
export function closeProject() { void saveNow(true); if (get().playing) stop(); set({ projectId: '', photo: false }) }
export { freeName, uid }
