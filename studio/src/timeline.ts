/** The open animation: where the playhead is, what is picked, and how changes in the scene become keys. */
import { create } from 'zustand'
import { READY, READY_BOT } from './clips'
import { editObjects, hooks, host, objectsById, scene, sceneOf, useStudio } from './store'
import type { Clip, ClipKey, ClipProp, ClipTrack, Obj, V3 } from './types'

interface Open { id: number; clip: string; time: number; bone: string; key: { track: number; i: number } | null; running: boolean }
export const useTimeline = create<{ open: Open | null; bones: string[] }>(() => ({ open: null, bones: [] }))
const get = () => useTimeline.getState().open
export const patch = (c: Partial<Open>) => { const o = get(); if (o) useTimeline.setState({ open: { ...o, ...c } }) }

export const animated = () => { const o = get(); return o ? scene().objects.find((k) => k.id === o.id) : undefined }
export const openClip = (o: Obj | undefined, name: string) => o?.clips?.find((c) => c.name === name)
const current = () => openClip(animated(), get()?.clip ?? '')
const round = (t: number) => Math.round(t * 1000) / 1000

/** Shows the moment under the playhead in the 3D view. */
function show(withClip = true) {
  const o = get(), c = current()
  if (!host || !o || useStudio.getState().playing) return
  if (!c) { close(); return }
  host.command('preview', { id: o.id, time: o.time, bone: o.bone, limbs: useTimeline.getState().bones.length > 0, ...(withClip && { clip: c }) })
}
export function open(id: number, clip: string) {
  stopPreview()
  useTimeline.setState({ open: { id, clip, time: 0, bone: '', key: null, running: false }, bones: (host?.command<string[]>('bones', { id }) as string[] | undefined) ?? [] })
  useStudio.setState((s) => ({ selected: [id], view: 'world', panel: 'timeline', tool: s.tool === 'select' || s.tool === 'sculpt' ? 'move' : s.tool }))
  show()
}
export function close() {
  if (!get()) return
  stopPreview()
  useTimeline.setState({ open: null, bones: [] })
  host?.command('preview', { id: 0 })
  if (useStudio.getState().panel === 'timeline') useStudio.setState({ panel: null })
}
export function seek(t: number, snap = true) {
  const c = current()
  if (!c) return
  const step = snap ? 0.05 : 0.001
  patch({ time: round(Math.min(c.length, Math.max(0, Math.round(t / step) * step))) })
  show(false)
}
export function pickBone(bone: string) {
  patch({ bone, key: null })
  if (bone) useStudio.setState({ tool: 'rotate', selected: [get()!.id] })
  show(false)
}

// ------------------------------------------------------------------ playing the preview
let frame = 0
function stopPreview() { cancelAnimationFrame(frame); frame = 0; patch({ running: false }) }
export function togglePreview() {
  if (frame) return stopPreview()
  const c = current()
  if (!c) return
  if (get()!.time >= c.length) patch({ time: 0 })
  patch({ running: true, key: null })
  let last = performance.now()
  const step = (now: number) => {
    const o = get(), clip = current()
    if (!o || !clip) return
    let t = o.time + Math.min(0.1, (now - last) / 1000)
    last = now
    if (t >= clip.length) { if (!clip.loop) { patch({ time: clip.length }); show(false); stopPreview(); return } t %= clip.length }
    patch({ time: t })
    show(false)
    frame = requestAnimationFrame(step)
  }
  frame = requestAnimationFrame(step)
}

// ------------------------------------------------------------------ changing the clip
export function editClip(key: string, f: (c: Clip) => Clip) {
  const o = get()
  if (o) editObjects(key && `clip${key}${o.id}${o.clip}`, (k) => (k.id === o.id ? { ...k, clips: k.clips?.map((c) => (c.name === o.clip ? f(c) : c)) } : k))
}
const same = (a: ClipTrack, b: { to?: string; bone?: string; prop: ClipProp }) => a.prop === b.prop && (a.to ?? '') === (b.to ?? '') && (a.bone ?? '') === (b.bone ?? '')
const START: Record<ClipProp, ClipKey['v']> = { pos: [0, 0, 0], rot: [0, 0, 0], scale: [1, 1, 1], color: '#ffffff', glow: 0, opacity: 1, light: 20, event: 'go' }
/** What the object looks like before any key says otherwise. */
function restOf(t: { to?: string; bone?: string; prop: ClipProp }): ClipKey['v'] {
  const o = animated(), who = t.to ? scene().objects.find((k) => k.name === t.to) : o
  const own = { color: who?.mat?.color ?? who?.light?.color ?? who?.text?.color, glow: who?.mat?.glow, opacity: who?.mat?.opacity, light: who?.light?.intensity }[t.prop as 'color']
  return (own as ClipKey['v']) ?? START[t.prop]
}
export function sample(t: ClipTrack, time: number, loop = false): ClipKey['v'] {
  if (t.prop === 'event' || !t.keys.length) return restOf(t)
  if (t.prop === 'color') return [...t.keys].reverse().find((k) => k.t <= time)?.v ?? t.keys[0].v
  const v = host?.command<{ v: V3 }>('sample', { track: t, time, loop })?.v ?? [0, 0, 0]
  return Array.isArray(START[t.prop]) ? (v.map((n) => +n.toFixed(4)) as V3) : +v[0].toFixed(4)
}
/** Puts a key at a time, replacing the one that is there. */
export function setKey(where: { to?: string; bone?: string; prop: ClipProp }, v: ClipKey['v'], time = get()?.time ?? 0) {
  let at = { track: 0, i: 0 }
  editClip('', (c) => {
    const tracks = [...c.tracks]
    let n = tracks.findIndex((t) => same(t, where))
    if (n < 0) {  // a movement needs somewhere to come from
      n = tracks.length
      tracks.push({ ...(where.to && { to: where.to }), ...(where.bone && { bone: where.bone }), prop: where.prop, keys: time > 0 && where.prop !== 'event' ? [{ t: 0, v: restOf(where) }] : [] })
    }
    const old = tracks[n].keys.find((k) => Math.abs(k.t - time) < 0.001)
    const keys = [...tracks[n].keys.filter((k) => k !== old), { ...old, t: round(time), v }].sort((a, b) => a.t - b.t)
    tracks[n] = { ...tracks[n], keys }
    at = { track: n, i: keys.findIndex((k) => k.t === round(time)) }
    return { ...c, tracks }
  })
  patch({ key: at })
}
export function changeKey(at: { track: number; i: number }, change: Partial<ClipKey>, merge = '') {
  let i = at.i
  editClip(merge, (c) => ({ ...c, tracks: c.tracks.map((t, n) => {
    if (n !== at.track) return t
    const now = { ...t.keys[at.i], ...change }, keys = [...t.keys.slice(0, at.i), now, ...t.keys.slice(at.i + 1)].sort((a, b) => a.t - b.t)
    i = keys.indexOf(now)
    return { ...t, keys }
  }) }))
  patch({ key: { track: at.track, i } })
}
export function removeKey(at: { track: number; i: number }) {
  editClip('', (c) => ({ ...c, tracks: c.tracks.map((t, n) => (n === at.track ? { ...t, keys: t.keys.filter((_, i) => i !== at.i) } : t)).filter((t) => t.keys.length) }))
  patch({ key: null })
}
export function removeTrack(track: number) { editClip('', (c) => ({ ...c, tracks: c.tracks.filter((_, i) => i !== track) })); patch({ key: null }) }

const freeClip = (o: Obj, name: string) => { let n = name; for (let i = 2; o.clips?.some((c) => c.name === n); i++) n = `${name} ${i}`; return n }
export function addClip(o: Obj, ready?: string) {
  const from = [...READY, ...READY_BOT].find((c) => c.name === ready), name = freeClip(o, from?.name ?? 'Animation')
  const clip: Clip = from ? { ...structuredClone(from), name } : { name, length: 2, tracks: [] }
  editObjects('', (k) => (k.id === o.id ? { ...k, clips: [...(k.clips ?? []), clip] } : k))
  open(o.id, name)
}
export function removeClip(o: Obj, name: string) {
  if (get()?.id === o.id && get()?.clip === name) close()
  editObjects('', (k) => { if (k.id !== o.id) return k; const clips = k.clips?.filter((c) => c.name !== name); return { ...k, clips: clips?.length ? clips : undefined, ...(k.anim === name && { anim: undefined }) } })
}
export function renameClip(name: string) {
  const o = get(), who = animated()
  if (!o || !who || !name || name === o.clip) return
  const to = freeClip(who, name), old = o.clip
  editObjects('', (k) => (k.id === o.id ? { ...k, clips: k.clips?.map((c) => (c.name === old ? { ...c, name: to } : c)), ...(k.anim === old && { anim: to }) } : k), {})
  patch({ clip: to })
}

// ------------------------------------------------------------------ the 3D view makes keys
/** The way to write a direction that is closest to where the track already is, so nothing spins the long way round. */
function near(v: V3, to: V3): V3 {
  const fit = (r: V3) => r.map((a, i) => a + 360 * Math.round((to[i] - a) / 360)) as V3, far = (r: V3) => r.reduce((s, a, i) => s + Math.abs(a - to[i]), 0)
  const a = fit(v), b = fit([180 - v[0], v[1] + 180, v[2] + 180])
  return (far(a) <= far(b) ? a : b).map((n) => +n.toFixed(2)) as V3
}
/** The name to write in a track for an object under the animated one; null when it is not part of it. */
function partName(id: number): string | undefined | null {
  const all = objectsById(scene()), root = get()!.id
  if (id === root) return undefined
  for (let o = all.get(id); o; o = o.parent ? all.get(o.parent) : undefined) if (o.id === root) return all.get(id)!.name
  return null
}
function before(where: { to?: string; bone?: string; prop: ClipProp }): V3 {
  const t = current()?.tracks.find((k) => same(k, where))
  return t ? (sample(t, get()!.time, current()!.loop) as V3) : [0, 0, 0]
}
hooks.transform = (e) => {
  const o = get()
  if (!o || useStudio.getState().playing) return false
  if (e.type === 'bend') {
    if (e.final) { const where = { bone: e.bone as string, prop: 'rot' as const }; stopPreview(); setKey(where, near(e.rot, before(where))) }
    return true
  }
  const items = (e.items as any[]).map((i) => ({ i, to: partName(i.id) })).filter((k) => k.to !== null)
  if (!items.length) return false
  if (!e.final) return true
  stopPreview()
  const tool = useStudio.getState().tool
  for (const { i, to } of items) {
    const where = { to: to ?? undefined, prop: (tool === 'rotate' ? 'rot' : tool === 'scale' ? 'scale' : 'pos') as ClipProp }
    setKey(where, where.prop === 'rot' ? near(i.offRot, before(where)) : where.prop === 'scale' ? i.offScale : i.offPos)
  }
  return true
}
hooks.limb = (bone) => { stopPreview(); pickBone(bone) }
hooks.synced = () => { if (get()) show() }

useStudio.subscribe((s, old) => {
  const o = get()
  if (!o) return
  if (s.projectId !== old.projectId || s.sceneId !== old.sceneId || (s.view !== old.view && s.view !== 'world')) return close()
  if (s.playing && !old.playing) stopPreview()
  if (s.project !== old.project) queueMicrotask(() => {
    if (!get()) return
    if (!current()) return close()
    if (!useStudio.getState().playing) show()
  })
  if (s.selected !== old.selected && o.bone && !(s.selected.length === 1 && s.selected[0] === o.id)) { patch({ bone: '' }); show(false) }
})
export const partsOf = (id: number) => { const all = sceneOf(useStudio.getState()).objects, r: Obj[] = []; const walk = (p: number) => { for (const o of all) if (o.parent === p) { r.push(o); walk(o.id) } }; walk(id); return r }
