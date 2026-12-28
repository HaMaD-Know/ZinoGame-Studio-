/** Everything about the screens of the UI tab that isn't drawing: places, looks, ready-made screens and changes. */
import type { BlockJson, BlocksState } from './blocks/gen'
import type { Project, UiItem, UiScreen } from './types'
import { blockScript } from './catalog'
import { DEF } from './blocks/defs'
import { mk } from './blocks/make'
import { dressed, freeName, link, listOf, made, namesIn, STYLES, styleOf, tidy, uid, withScreens, type Draft, type Piece } from './ready'
import { edit, openFile, screenOf, toast, useStudio } from './store'

export { PIECES, READY_SCREENS, STYLES, styleOf } from './ready'


// ------------------------------------------------------------------ places (the same sums as Screens::box in the engine)
export interface Rect { x: number; y: number; w: number; h: number }
export interface Size { w: number; h: number }  // of the display, in units
export const units = (w: number, h: number): Size => { const u = Math.min(w, h) / 720; return { w: w / u, h: h / u } }
const side = (pin: string, a: string, b: string) => (pin.includes(a) ? 0 : pin.includes(b) ? 1 : 0.5)
export const anchor = (pin: string): [number, number] => [side(pin, 'l', 'r'), side(pin, 't', 'b')]
export function rectOf(i: UiItem, s: Size): Rect {
  const [ax, ay] = anchor(i.pin), w = i.fillW ? s.w - 2 * i.x : Math.min(i.w, s.w), h = i.fillH ? s.h - 2 * i.y : Math.min(i.h, s.h)
  return { x: i.fillW ? i.x : s.w * ax + i.x - w * ax, y: i.fillH ? i.y : s.h * ay + i.y - h * ay, w, h }
}
const whole = (v: number) => Math.round(v)
/** The item with this place on this display, whatever it is pinned to. */
export function placed<T extends UiItem>(i: T, r: Rect, s: Size, pin = i.pin): T {
  const [ax, ay] = anchor(pin)
  return { ...i, pin, ...(i.fillW ? { x: whole(r.x) } : { x: whole(r.x + r.w * ax - s.w * ax), w: whole(r.w) }), ...(i.fillH ? { y: whole(r.y) } : { y: whole(r.y + r.h * ay - s.h * ay), h: whole(r.h) }) }
}
const inside = (a: Rect, b: Rect) => a.x >= b.x - 1 && a.y >= b.y - 1 && a.x + a.w <= b.x + b.w + 1 && a.y + a.h <= b.y + b.h + 1
/** What lies on a box and moves along with it. */
export function onTop(items: UiItem[], box: UiItem, s: Size): UiItem[] {
  if (box.type !== 'panel' || box.carry === false) return []
  const r = rectOf(box, s)
  return items.slice(items.indexOf(box) + 1).filter((i) => inside(rectOf(i, s), r))
}
/** Where an item should be pinned: to its box if it lies on one, else to the nearest corner, side or the middle. */
export function pinFor(i: UiItem, items: UiItem[], s: Size): string {
  if (i.fixed) return i.pin
  const r = rectOf(i, s), box = items.slice(0, items.indexOf(i)).reverse().find((k) => k.type === 'panel' && k.id !== i.id && inside(r, rectOf(k, s)))
  if (box) return box.pin
  const cx = (r.x + r.w / 2) / s.w, cy = (r.y + r.h / 2) / s.h
  return ((cy < 0.36 ? 't' : cy > 0.64 ? 'b' : '') + (cx < 0.36 ? 'l' : cx > 0.64 ? 'r' : '')) || 'c'
}

export const DEVICES: [string, string, number, number][] = [
  ['phone', 'Phone', 844, 390], ['tablet', 'Tablet', 1180, 820], ['computer', 'Computer', 1600, 900], ['phone-up', 'Phone, upright', 390, 844], ['tablet-up', 'Tablet, upright', 820, 1180],
]

// ------------------------------------------------------------------ changes
/** Changes the open screen. */
export const editUi = (key: string, f: (s: UiScreen) => UiScreen, also = {}) => edit(key && `ui${key}`, (p) => { const now = screenOf(useStudio.getState()); return now ? { ...p, screens: listOf(p).map((s) => (s === now ? f(s) : s)) } : p }, also)
export const editItems = (key: string, ids: string[], f: (i: UiItem) => UiItem) => editUi(key + ids.join(), (s) => ({ ...s, items: s.items.map((i) => (ids.includes(i.id) ? tidy(f(i)) : i)) }))
export function addReady(...ids: string[]) {
  let first = ''
  edit('', (p) => { const [n, id] = withScreens(p, ids); first = id; return n }, { picked: [] })
  useStudio.setState({ screenId: first })
}
export function addPiece(d: Piece | Draft) {
  const list: Draft[] = 'make' in d ? (d as Piece).make : [d as Draft]
  if (!screenOf(useStudio.getState())) addReady('empty')
  const names = new Set(namesIn(useStudio.getState().project)), items: UiItem[] = []
  editUi('', (s) => {
    for (const k of list) {
      const i = made(k, names, styleOf(useStudio.getState().project))
      const near = units(844, 390), hit = () => { const a = rectOf(i, near); return [...s.items, ...items].find((o) => { const b = rectOf(o, near); return o.type !== 'panel' && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h }) }
      const { x, y } = i, up = i.pin.includes('b')  // looks for a free place above or below what is there
      let o: UiItem | undefined, n = 0
      if (i.type !== 'panel') while ((o = hit()) && n++ < 12) { const a = rectOf(i, near), b = rectOf(o, near); i.y = whole(i.y + (up ? b.y - 16 - (a.y + a.h) : b.y + b.h + 16 - a.y)) }
      const r = rectOf(i, near)
      if (o || r.y < 0 || r.y + r.h > near.h) { i.x = x; i.y = y; while (s.items.some((k) => k.x === i.x && k.y === i.y && k.pin === i.pin)) { i.x += i.pin.includes('r') ? -30 : 30; i.y += up ? -30 : 30 } }
      items.push(i)
    }
    return { ...s, items: [...s.items, ...items] }
  })
  edit('', link)
  useStudio.setState({ picked: items.map((i) => i.id) })
}
export const removeItems = () => { const ids = useStudio.getState().picked; if (ids.length) editUi('', (s) => ({ ...s, items: s.items.filter((i) => !ids.includes(i.id)) }), { picked: [] }) }
let clip: UiItem[] = []
export function copyItems() { const s = useStudio.getState(), on = screenOf(s)?.items.filter((i) => s.picked.includes(i.id)) ?? []; if (on.length) { clip = on; toast(on.length === 1 ? `Copied ${on[0].name}` : `Copied ${on.length} things`) } }
export function pasteItems(list = clip) {
  if (!list.length || !screenOf(useStudio.getState())) return
  const names = new Set(namesIn(useStudio.getState().project)), here = new Set(screenOf(useStudio.getState())!.items.map((i) => i.id))
  const added = list.map((i) => { const name = freeName(names, i.name), by = here.has(i.id) ? 24 : 0; names.add(name); return { ...i, id: uid(), name, x: i.x + (i.fillW ? 0 : by), y: i.y + (i.fillH ? 0 : by) } })
  editUi('', (s) => ({ ...s, items: [...s.items, ...added] }), { picked: added.map((i) => i.id) })
}
export const duplicateItems = () => { const s = useStudio.getState(); pasteItems(screenOf(s)?.items.filter((i) => s.picked.includes(i.id)) ?? []) }
export function layer(by: 1 | -1) {
  const ids = useStudio.getState().picked
  editUi('', (s) => {
    const items = [...s.items]
    for (let n = by > 0 ? items.length - 2 : 1; n >= 0 && n < items.length; n -= by) if (ids.includes(items[n].id) && !ids.includes(items[n + by].id)) [items[n], items[n + by]] = [items[n + by], items[n]]
    return { ...s, items }
  })
}
export function moveLayer(id: string, before: string) {
  editUi('', (s) => { const i = s.items.find((k) => k.id === id); if (!i || id === before) return s; const rest = s.items.filter((k) => k.id !== id), at = rest.findIndex((k) => k.id === before); rest.splice(at + 1, 0, i); return { ...s, items: rest } })
}
/** Lines up the selected items with each other; a single one with the display. */
export function arrange(how: string, size: Size) {
  const ids = useStudio.getState().picked, all = screenOf(useStudio.getState())?.items.filter((i) => ids.includes(i.id)) ?? []
  if (!all.length) return
  const r = new Map(all.map((i) => [i.id, rectOf(i, size)])), v = [...r.values()], one = v.length < 2
  const x0 = one ? 0 : Math.min(...v.map((k) => k.x)), x1 = one ? size.w : Math.max(...v.map((k) => k.x + k.w)), y0 = one ? 0 : Math.min(...v.map((k) => k.y)), y1 = one ? size.h : Math.max(...v.map((k) => k.y + k.h))
  for (const k of v) {
    if (how === 'left') k.x = x0; else if (how === 'center') k.x = (x0 + x1 - k.w) / 2; else if (how === 'right') k.x = x1 - k.w
    else if (how === 'top') k.y = y0; else if (how === 'middle') k.y = (y0 + y1 - k.h) / 2; else if (how === 'bottom') k.y = y1 - k.h
  }
  if (how === 'spread' && v.length > 2) { const s = [...v].sort((a, b) => a.y - b.y), gap = (y1 - y0 - s.reduce((a, k) => a + k.h, 0)) / (s.length - 1); let y = y0; for (const k of s) { k.y = y; y += k.h + gap } }
  putRects(r, size)
}
/** Stores new places, and pins what wasn't pinned by hand to where it is now. */
export function putRects(r: Map<string, Rect>, size: Size, key = '', settle = true) {
  editUi(key, (s) => {
    let items = s.items.map((i) => (r.has(i.id) ? placed(i, r.get(i.id)!, size) : i))
    if (settle) items = items.map((i) => (r.has(i.id) ? placed(i, r.get(i.id)!, size, pinFor(i, items, size)) : i))
    return { ...s, items }
  })
}
export function wear(id: string, everywhere: boolean) {
  const st = STYLES.find((s) => s.id === id)!, now = screenOf(useStudio.getState())
  edit('', (p) => ({ ...p, settings: { ...p.settings, uiStyle: id }, screens: listOf(p).map((s) => (everywhere || s === now ? dressed(s, st) : s)) }))
}
export function duplicateScreen(s: UiScreen) {
  const names = new Set(namesIn(useStudio.getState().project)), id = uid()
  edit('', (p) => ({ ...p, screens: [...listOf(p), { ...s, id, name: freeName(listOf(p).map((k) => k.name), s.name), items: s.items.map((i) => { const name = freeName(names, i.name); names.add(name); return { ...i, id: uid(), name } }) }] }), { screenId: id, picked: [] })
}
export function removeScreen(id: string) { edit('', (p) => ({ ...p, screens: listOf(p).filter((s) => s.id !== id) }), { screenId: listOf(useStudio.getState().project).find((s) => s.id !== id)?.id ?? '', picked: [] }) }

// ------------------------------------------------------------------ names, which blocks use too
/** Blocks that mean an item or a screen by name follow when it is renamed. C++ stays as it is written. */
function renamed(p: Project, kind: string, from: string, to: string): Project {
  const scripts = p.scripts.map((s) => {
    if (s.mode !== 'blocks' || !JSON.stringify(s.blocks ?? '').includes(JSON.stringify(from))) return s
    let hit = false
    const walk = (v: unknown): unknown => {
      if (Array.isArray(v)) return v.map(walk)
      if (!v || typeof v !== 'object') return v
      const o = Object.fromEntries(Object.entries(v).map(([k, x]) => [k, walk(x)])) as Record<string, any>
      const d = typeof o.type === 'string' ? DEF.get(o.type) : undefined
      if (d && o.fields) for (const slot of d.slots) if (slot.kind === kind && o.fields[slot.name] === from) { o.fields = { ...o.fields, [slot.name]: to }; hit = true }
      return o
    }
    const blocks = walk(s.blocks) as BlocksState
    return hit ? blockScript(s.id, s.name, blocks) : s
  })
  return { ...p, scripts }
}
export function renameItem(id: string, name: string) {
  const p = useStudio.getState().project, i = listOf(p).flatMap((s) => s.items).find((k) => k.id === id)
  if (!i || !name.trim() || i.name === name.trim()) return
  const n = freeName(namesIn(p).filter((k) => k !== i.name), name.trim())
  edit('', (q) => renamed({ ...q, screens: listOf(q).map((s) => ({ ...s, items: s.items.map((k) => (k.id === id ? { ...k, name: n } : k)) })) }, 'uiitem', i.name, n))
}
export function renameScreen(id: string, name: string) {
  const p = useStudio.getState().project, s = listOf(p).find((k) => k.id === id)
  if (!s || !name.trim() || s.name === name.trim()) return
  const n = freeName(listOf(p).filter((k) => k !== s).map((k) => k.name), name.trim())
  edit('', (q) => renamed({ ...q, screens: listOf(q).map((k) => (k.id === id ? { ...k, name: n } : k)) }, 'uiscreen', s.name, n))
}
/** Opens the blocks that run when this item is used, and makes them if there are none. */
export function program(i: UiItem) {
  const type = i.type === 'button' ? 'on_button' : 'on_change', p = useStudio.getState().project
  const hat = (): BlockJson => mk(type, { n: i.name })
  const has = (s: { blocks?: unknown }) => ((s.blocks as BlocksState | undefined)?.blocks?.blocks ?? []).some((b) => b.type === type && b.fields?.n === i.name)
  const old = p.scripts.find((s) => s.mode === 'blocks' && has(s))
  if (old) return openFile(old.id)
  const mine = p.scripts.find((s) => s.mode === 'blocks' && s.name === 'Screens'), id = mine?.id ?? uid()
  edit('', (q) => {
    const state = (mine?.blocks as BlocksState | undefined) ?? ({ blocks: { languageVersion: 0, blocks: [] } } as unknown as BlocksState), list = state.blocks?.blocks ?? []
    const b = { ...hat(), x: 24, y: list.reduce((m, k) => Math.max(m, (k.y ?? 0) + 190), 24) }
    const s = blockScript(id, 'Screens', { ...state, blocks: { ...state.blocks, blocks: [...list, b] } } as BlocksState)
    const scripts = mine ? q.scripts.map((k) => (k === mine ? s : k)) : [...q.scripts, s]
    // it needs something to run on, in every scene
    const scenes = q.scenes.map((c) => (c.objects.some((o) => o.scripts?.includes(id)) ? c : { ...c, objects: [...c.objects, { id: c.objects.reduce((m, o) => Math.max(m, o.id), 0) + 1, name: 'Screens', pos: [0, 0, 0] as [number, number, number], scripts: [id] }] }))
    return { ...q, scripts, scenes }
  })
  openFile(id)
}
/** Values that can be shown: what the engine knows, and what the scripts of this game use. */
export function valueNames(p: Project): [string, string][] {
  const found = new Set<string>()
  for (const s of p.scripts) for (const m of s.code.matchAll(/\b(?:setShared|changeShared|shared|save|load|setValue|setBar|setLabel)\s*\(\s*"([^"{}:]+)"/g)) if (!m[1].startsWith('touch.')) found.add(m[1])
  for (const s of listOf(p)) for (const i of s.items) if (typeof i.from === 'string' && i.from) found.add(i.from)
  const known: [string, string][] = [['score', 'Score'], ['time', 'Time since the start'], ['speed', 'Speed of the player in km/h'], ['nitro', 'Nitro of an arcade car'], ['volume', 'Sound volume'], ['music', 'Music volume']]
  return [...known, ...[...found].filter((n) => !known.some((k) => k[0] === n)).map((n): [string, string] => [n, n])]
}
