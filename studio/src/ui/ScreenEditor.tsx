/** The UI tab: screens and layers on the left, the display in the middle, the looks of what is selected on the right. */
import { useEffect, useLayoutEffect, useRef, useState, type CSSProperties, type PointerEvent as Pointer, type ReactNode } from 'react'
import { addPiece, addReady, anchor, arrange, copyItems, DEVICES, duplicateItems, duplicateScreen, editItems, editUi, layer, moveLayer, onTop, pasteItems, PIECES, pinFor, placed, program, putRects, READY_SCREENS, rectOf, removeItems, removeScreen, renameItem, renameScreen, styleOf, STYLES, units, valueNames, wear, type Rect, type Size } from '../screens'
import { host, redo, screenOf, showScreens, undo, useStudio } from '../store'
import { importFiles } from '../files'
import { recall, remember } from '../db'
import type { UiItem, UiScreen, UiType } from '../types'
import type { Field } from '../fields'
import { CHOICES } from '../blocks/defs'
import { ask, confirm, Dialog } from './Dialogs'
import { Icon, PICTOGRAMS } from './Icon'
import { Group, Num, Row, useChoices } from './Inspector'

const KIND: Record<UiType, string> = { text: 'text', button: 'uibutton', image: 'image', bar: 'uibar', dial: 'uidial', panel: 'rounded', switch: 'uiswitch', slider: 'tune' }
const opens = (s: UiScreen, scenes: { id: string; name: string }[]) => {
  const w = s.when === 'open' ? 'opens first' : s.when === 'start' ? 'always there' : s.when === 'win' ? 'after winning' : s.when === 'lose' ? 'after losing' : s.key ? `key: ${s.key}` : 'when asked for'
  const at = s.scene && scenes.find((c) => c.id === s.scene)
  return at ? `${w}, in ${at.name}` : w
}
const useScreen = () => useStudio(screenOf)
const pick = (picked: string[]) => useStudio.setState({ picked })
let shown: Size = units(844, 390)  // the display in units, for buttons outside the stage

// ------------------------------------------------------------------ left
export function Screens() {
  const p = useStudio((s) => s.project), now = useScreen(), picked = useStudio((s) => s.picked), list = p.screens ?? [], [more, setMore] = useState(false), [over, setOver] = useState(''), drag = useRef('')
  const choose = (e: { shiftKey: boolean; metaKey: boolean; ctrlKey: boolean }, id: string) => pick(e.shiftKey || e.metaKey || e.ctrlKey ? (picked.includes(id) ? picked.filter((i) => i !== id) : [...picked, id]) : [id])
  return (
    <section className="objects screens">
      <ul className="fit">
        {list.map((s) => (
          <li key={s.id} className={s === now ? 'on' : ''}>
            <button className="name" aria-pressed={s === now} onClick={() => useStudio.setState({ screenId: s.id, picked: [] })} onDoubleClick={async () => { const n = await ask('Name of this screen', s.name, 'Rename'); if (n) renameScreen(s.id, n) }}><Icon name="screen" size={17} /><span>{s.name}</span><small>{opens(s, p.scenes)}</small></button>
            {s === now && <><button className="eye" aria-label={`Duplicate ${s.name}`} title="Duplicate" onClick={() => duplicateScreen(s)}><Icon name="copy" size={15} /></button><button className="eye" aria-label={`Delete ${s.name}`} title="Delete" onClick={async () => { if (!s.items.length || await confirm(`Delete the screen ${s.name}?`, 'Delete', 'You can still undo this.')) removeScreen(s.id) }}><Icon name="trash" size={15} /></button></>}
          </li>
        ))}
      </ul>
      <button onClick={() => setMore(true)}><Icon name="plus" size={16} />New screen</button>
      {more && <NewScreen onClose={() => setMore(false)} />}
      {now && <>
        <h3>On this screen</h3>
        <ul>
          {[...now.items].reverse().map((i) => (
            <li key={i.id} className={(picked.includes(i.id) ? 'on ' : '') + (over === i.id ? 'over ' : '') + (i.hidden ? 'dim' : '')} draggable onDragStart={(e) => { drag.current = i.id; e.dataTransfer.effectAllowed = 'move' }} onDragOver={(e) => { e.preventDefault(); setOver(i.id) }} onDragLeave={() => setOver('')} onDrop={() => { setOver(''); moveLayer(drag.current, i.id) }}>
              <button className="name" aria-pressed={picked.includes(i.id)} onClick={(e) => choose(e, i.id)} onDoubleClick={async () => { const n = await ask('Name of this item', i.name, 'Rename'); if (n) renameItem(i.id, n) }}><Icon name={KIND[i.type]} size={17} /><span>{i.name}</span></button>
              <button className="eye" aria-label={i.hidden ? `Show ${i.name}` : `Hide ${i.name}`} title={i.hidden ? 'Hidden until a script shows it' : 'Hide until a script shows it'} onClick={() => editItems('', [i.id], (k) => ({ ...k, hidden: k.hidden ? undefined : true }))}><Icon name={i.hidden ? 'hidden' : 'eye'} size={16} /></button>
            </li>
          ))}
        </ul>
        {!now.items.length && <p className="hint">Nothing here yet. Open Add and put a button on the screen.</p>}
      </>}
      {picked.length > 0 && (
        <footer className="row">
          <button title="In front" aria-label="In front" onClick={() => layer(1)}><Icon name="front" /></button>
          <button title="Behind" aria-label="Behind" onClick={() => layer(-1)}><Icon name="behind" /></button>
          <button title="Make a second one (Ctrl+D)" aria-label="Duplicate" onClick={duplicateItems}><Icon name="copy" /></button>
          <button title="Delete" aria-label="Delete" onClick={removeItems}><Icon name="trash" /></button>
        </footer>
      )}
    </section>
  )
}
function NewScreen({ onClose }: { onClose: () => void }) {
  return (
    <Dialog label="New screen" onClose={onClose}>
      <h2>New screen</h2>
      <div className="ready">{READY_SCREENS.map((r) => <button key={r.id} onClick={() => { onClose(); addReady(r.id) }}><Icon name={r.icon} size={26} /><b>{r.name}</b><small>{r.tip}</small></button>)}</div>
      <footer><button onClick={onClose}>Cancel</button></footer>
    </Dialog>
  )
}
export function AddToScreen() {
  const all = useStudio((s) => s.project.assets), file = useRef<HTMLInputElement>(null), images = all.filter((a) => a.type === 'image')
  const add = (f: () => void) => { f(); if (innerWidth < 860) useStudio.setState({ panel: null }) }
  return (
    <section className="add"><div className="scroll">
      {PIECES.map((g) => <div key={g.name}><h3>{g.name}</h3><div className="tiles">{g.items.map((i) => <button key={i.name} title={i.tip} onClick={() => add(() => addPiece(i))}><Icon name={i.icon} size={26} /><span>{i.name}</span></button>)}</div></div>)}
      <h3>Your pictures</h3>
      <div className="tiles">
        {images.map((a) => <button key={a.id} onClick={() => add(() => addPiece({ name: a.name, type: 'image', image: a.id, x: 0, y: 0, w: 280, h: 280, pin: 'c', color: '#ffffff' }))}><img src={a.data} alt="" /><span>{a.name}</span></button>)}
        <button onClick={() => file.current!.click()}><Icon name="import" size={26} /><span>Import…</span></button>
      </div>
      <input ref={file} id="import-pictures" type="file" multiple hidden accept=".png,.jpg,.jpeg,.webp" onChange={(e) => { void importFiles([...e.target.files!]); e.target.value = '' }} />
    </div></section>
  )
}

// ------------------------------------------------------------------ the display
type Drag = { kind: 'move' | string; x: number; y: number; from: Map<string, Rect>; still: Rect[]; moved: boolean; id: string; again: boolean }
const HANDLES = ['nw', 'n', 'ne', 'e', 'se', 's', 'sw', 'w']
export function Stage() {
  const s = useScreen(), picked = useStudio((k) => k.picked), [kind, setKind] = useState<string>(() => recall('device', innerHeight > innerWidth ? 'phone-up' : 'phone')), device = DEVICES.find((d) => d[0] === kind) ?? DEVICES[0]
  const area = useRef<HTMLDivElement>(null), [box, setBox] = useState({ x: 0, y: 0, w: 1, h: 1 }), [lines, setLines] = useState<{ x?: number; y?: number }[]>([]), [band, setBand] = useState<Rect | null>(null)
  const drag = useRef<Drag | null>(null)
  useLayoutEffect(() => {
    const fit = () => {
      const r = area.current!.getBoundingClientRect(), k = Math.min(r.width / device[2], r.height / device[3]), w = Math.max(1, Math.floor(device[2] * k)), h = Math.max(1, Math.floor(device[3] * k))
      setBox({ x: Math.round((r.width - w) / 2), y: Math.round((r.height - h) / 2), w, h })
    }
    fit()
    const o = new ResizeObserver(fit)
    o.observe(area.current!)
    return () => o.disconnect()
  }, [kind])
  useLayoutEffect(() => {  // the engine draws into the same box
    const c = host?.canvas
    if (!c) return
    const a = area.current!
    Object.assign(c.style, { left: `${a.offsetLeft + box.x}px`, top: `${a.offsetTop + box.y}px`, width: `${box.w}px`, height: `${box.h}px`, right: 'auto', bottom: 'auto' })
  }, [box])
  useEffect(() => { showScreens(); return () => { if (host) for (const k of ['left', 'top', 'width', 'height', 'right', 'bottom'] as const) host.canvas.style[k] = '' } }, [])
  const size = units(box.w, box.h), u = Math.min(box.w, box.h) / 720
  shown = size
  const items = s?.items ?? [], css = (r: Rect): CSSProperties => ({ left: r.x * u, top: r.y * u, width: r.w * u, height: r.h * u })
  const chosen = items.filter((i) => picked.includes(i.id))

  const start = (e: Pointer, kind: string, i?: UiItem) => {
    if (e.button > 0) return
    e.stopPropagation()
    area.current!.setPointerCapture(e.pointerId)
    let ids = picked
    const add = e.shiftKey || e.metaKey || e.ctrlKey, was = !!i && picked.includes(i.id)
    if (i && !was) { ids = add ? [...picked, i.id] : [i.id]; pick(ids) }
    const main = items.filter((k) => ids.includes(k.id)), all = kind === 'move' ? new Set(main.flatMap((k) => [k, ...onTop(items, k, size)])) : new Set(main)
    drag.current = { kind, x: e.clientX, y: e.clientY, from: new Map([...all].map((k) => [k.id, rectOf(k, size)])), still: items.filter((k) => !all.has(k)).map((k) => rectOf(k, size)), moved: false, id: i?.id ?? '', again: was }
    if (add && was && i) { pick(picked.filter((k) => k !== i.id)); drag.current = null }
  }
  const empty = (e: Pointer) => {
    if (e.button > 0) return
    area.current!.setPointerCapture(e.pointerId)
    if (!e.shiftKey) pick([])
    const r = area.current!.getBoundingClientRect()
    drag.current = { kind: 'band', x: (e.clientX - r.left - box.x) / u, y: (e.clientY - r.top - box.y) / u, from: new Map(), still: [], moved: false, id: '', again: false }
  }
  const move = (e: Pointer) => {
    const d = drag.current
    if (!d) return
    if (d.kind === 'band') {
      const a = area.current!.getBoundingClientRect(), x = (e.clientX - a.left - box.x) / u, y = (e.clientY - a.top - box.y) / u, r = { x: Math.min(x, d.x), y: Math.min(y, d.y), w: Math.abs(x - d.x), h: Math.abs(y - d.y) }
      setBand(r)
      pick(items.filter((i) => { const k = rectOf(i, size); return k.x >= r.x && k.y >= r.y && k.x + k.w <= r.x + r.w && k.y + k.h <= r.y + r.h }).map((i) => i.id))
      return
    }
    let dx = (e.clientX - d.x) / u, dy = (e.clientY - d.y) / u
    if (!d.moved && Math.hypot(dx * u, dy * u) < 4) return
    d.moved = true
    const v = [...d.from.values()], b = { x: Math.min(...v.map((r) => r.x)), y: Math.min(...v.map((r) => r.y)), w: 0, h: 0 }
    b.w = Math.max(...v.map((r) => r.x + r.w)) - b.x
    b.h = Math.max(...v.map((r) => r.y + r.h)) - b.y
    // edges and middles of everything else, and of the display itself
    const near = 7 / u, xs = [0, 24, size.w / 2, size.w - 24, size.w, ...d.still.flatMap((r) => [r.x, r.x + r.w / 2, r.x + r.w])], ys = [0, 24, size.h / 2, size.h - 24, size.h, ...d.still.flatMap((r) => [r.y, r.y + r.h / 2, r.y + r.h])]
    const guides: { x?: number; y?: number }[] = []
    const snap = (at: number[], to: number[], axis: 'x' | 'y') => {
      if (e.altKey) return 0
      let best = near, by = 0, line = 0
      for (const a of at) for (const t of to) if (Math.abs(t - a) < best) { best = Math.abs(t - a); by = t - a; line = t }
      if (best < near) guides.push({ [axis]: line })
      return by
    }
    const next = new Map<string, Rect>()
    if (d.kind === 'move') {
      if (e.shiftKey) { if (Math.abs(dx) > Math.abs(dy)) dy = 0; else dx = 0 }
      dx += snap([b.x + dx, b.x + dx + b.w / 2, b.x + dx + b.w], xs, 'x')
      dy += snap([b.y + dy, b.y + dy + b.h / 2, b.y + dy + b.h], ys, 'y')
      for (const [id, r] of d.from) next.set(id, { ...r, x: r.x + dx, y: r.y + dy })
    } else {
      const l = d.kind.includes('w'), r = d.kind.includes('e'), t = d.kind.includes('n'), o = d.kind.includes('s')
      if (l || r) dx += snap([(l ? b.x : b.x + b.w) + dx], xs, 'x')
      if (t || o) dy += snap([(t ? b.y : b.y + b.h) + dy], ys, 'y')
      let w = Math.max(16, b.w + (r ? dx : l ? -dx : 0)), h = Math.max(16, b.h + (o ? dy : t ? -dy : 0))
      if (e.shiftKey && (l || r) && (t || o)) { const k = Math.max(w / b.w, h / b.h); w = b.w * k; h = b.h * k }
      const x = l ? b.x + b.w - w : b.x, y = t ? b.y + b.h - h : b.y
      for (const [id, q] of d.from) next.set(id, { x: x + ((q.x - b.x) * w) / b.w, y: y + ((q.y - b.y) * h) / b.h, w: (q.w * w) / b.w, h: (q.h * h) / b.h })
    }
    setLines(guides)
    putRects(next, size, 'drag', false)
  }
  const end = () => {
    const d = drag.current
    drag.current = null
    setLines([])
    setBand(null)
    if (!d || d.kind === 'band') return
    if (!d.moved) { if (d.again && d.id && picked.length > 1) pick([d.id]); return }
    const now = screenOf(useStudio.getState())!
    putRects(new Map(now.items.filter((i) => d.from.has(i.id)).map((i) => [i.id, rectOf(i, size)])), size, 'drag')
  }
  useKeys(size)
  const f = chosen.length ? chosen.map((i) => rectOf(i, size)).reduce((a, r) => { const x = Math.min(a.x, r.x), y = Math.min(a.y, r.y); return { x, y, w: Math.max(a.x + a.w, r.x + r.w) - x, h: Math.max(a.y + a.h, r.y + r.h) - y } }) : null
  return (
    <div className="stage">
      <div className="devices" role="toolbar" aria-label="Preview">
        <select id="device" aria-label="Device" value={kind} onChange={(e) => { setKind(e.target.value); remember('device', e.target.value) }}>{DEVICES.map((d) => <option key={d[0]} value={d[0]}>{d[1]}</option>)}</select>
        {s && <button title="Shows how the screen opens" onClick={() => showScreens(false, true)}><Icon name="film" size={17} />Animation</button>}
        {chosen.length > 0 && <span className="line">{([['left', 'Left'], ['center', 'Centre'], ['right', 'Right'], ['top', 'Top'], ['middle', 'Middle'], ['bottom', 'Bottom'], ...(chosen.length > 2 ? [['spread', 'Same gaps']] : [])] as [string, string][]).map(([k, l]) => <button key={k} aria-label={`Line up: ${l}`} title={l} onClick={() => arrange(k, size)}><Icon name={'to-' + k} size={18} /></button>)}</span>}
      </div>
      <div className="area" ref={area} onPointerDown={empty} onPointerMove={move} onPointerUp={end} onPointerCancel={end}>
        <div className="display" style={{ left: box.x, top: box.y, width: box.w, height: box.h }}>
          {items.map((i) => <div key={i.id} className={'item' + (picked.includes(i.id) ? ' on' : '') + (i.type === 'panel' ? ' box' : '')} data-name={i.name} style={{ ...css(rectOf(i, size)), ...(i.turn ? { rotate: `${i.turn}deg` } : {}) }} onPointerDown={(e) => start(e, 'move', i)} onDoubleClick={() => { useStudio.setState((k) => ({ panel: k.panel ? 'inspect' : k.panel })); setTimeout(() => (document.getElementById('ui-text') as HTMLTextAreaElement | null)?.select()) }} />)}
          {f && <div className={'frame' + (f.w * u < 64 ? ' slim' : '') + (f.h * u < 64 ? ' flat' : '')} style={css(f)}>{chosen.length === 1 && <b className="pin" title="It keeps its distance from here" style={pinSpot(chosen[0], size, u, f)} />}{HANDLES.map((h) => <i key={h} className={h} onPointerDown={(e) => start(e, h)} />)}</div>}
          {band && <div className="band" style={css(band)} />}
          {lines.map((l, n) => <hr key={n} style={l.x !== undefined ? { left: l.x * u, top: 0, bottom: 0, width: 1 } : { top: l.y! * u, left: 0, right: 0, height: 1 }} />)}
        </div>
      </div>
      {!s && <div className="none"><h2>Menus and displays</h2><p>Make a main menu, a score display or a pause screen. Drag things into place, then press Play.</p><div className="row wrap"><button className="main" onClick={() => { addReady('menu', 'display', 'pause', 'settings', 'win', 'lose') }}><Icon name="screen" size={18} />Add a complete set</button><button onClick={() => addReady('empty')}><Icon name="plus" size={18} />Empty screen</button></div></div>}
    </div>
  )
}
function pinSpot(i: UiItem, s: Size, u: number, f: Rect): CSSProperties { const [ax, ay] = anchor(i.pin), k = (v: number) => (v === 0 ? 5 : v === 1 ? -5 : 0); return { left: (s.w * ax - f.x) * u + k(ax), top: (s.h * ay - f.y) * u + k(ay) } }
function useKeys(size: Size) {
  const now = useRef(size)
  now.current = size
  useEffect(() => {
    const on = (e: KeyboardEvent) => {
      const s = useStudio.getState(), a = document.activeElement
      if (s.view !== 'ui' || s.playing || document.querySelector('dialog[open]') || a?.matches('input:not([type=range]):not([type=checkbox]), textarea, select')) return
      const cmd = e.ctrlKey || e.metaKey, k = e.key.toLowerCase(), screen = screenOf(s)
      const go = (f: () => void) => { e.preventDefault(); f() }
      if (cmd) {
        if (k === 'z') go(e.shiftKey ? redo : undo); else if (k === 'y') go(redo); else if (k === 'c') go(copyItems); else if (k === 'v') go(() => pasteItems()); else if (k === 'd') go(duplicateItems)
        else if (k === 'x') go(() => { copyItems(); removeItems() }); else if (k === 'a') go(() => pick(screen?.items.map((i) => i.id) ?? []))
        return
      }
      if (k === 'escape') pick([])
      else if (k === 'delete' || k === 'backspace') go(removeItems)
      else if (k === ']' || k === '[') go(() => layer(k === ']' ? 1 : -1))
      else if (k.startsWith('arrow') && s.picked.length && screen) go(() => {
        const n = e.shiftKey ? 10 : 1, dx = k === 'arrowleft' ? -n : k === 'arrowright' ? n : 0, dy = k === 'arrowup' ? -n : k === 'arrowdown' ? n : 0
        const all = new Set(screen.items.filter((i) => s.picked.includes(i.id)).flatMap((i) => [i, ...onTop(screen.items, i, now.current)]))
        putRects(new Map([...all].map((i) => { const r = rectOf(i, now.current); return [i.id, { ...r, x: r.x + dx, y: r.y + dy }] })), now.current, 'nudge')
      })
    }
    addEventListener('keydown', on)
    return () => removeEventListener('keydown', on)
  }, [])
}

// ------------------------------------------------------------------ right
const num = (k: string, label: string, d: number, min?: number, max?: number, step = 1, tip?: string): Field => ({ k, label, t: 'num', d, min, max, step, slider: min !== undefined && max !== undefined, tip })
const yes = (k: string, label: string, tip?: string, d = false): Field => ({ k, label, t: 'bool', d, tip })
const one = (k: string, label: string, d: string, of: string | [string, string][], tip?: string): Field => ({ k, label, t: 'pick', d, of, tip })
const ANIM: [string, string][] = [['none', 'Nothing'], ['fade', 'Fade in'], ['pop', 'Pop'], ['left', 'From the left'], ['right', 'From the right'], ['up', 'From above'], ['down', 'From below']]
const IDLE: [string, string][] = [['', 'Nothing'], ['pulse', 'Pulse'], ['float', 'Float'], ['swing', 'Swing'], ['spin', 'Spin'], ['blink', 'Blink']]
const DO: [string, string][] = [['', 'Only its code'], ['show', 'Open a screen'], ['swap', 'Go to a screen'], ['close', 'Close this screen'], ['restart', 'Start this scene again'], ['scene', 'Go to a scene'], ['begin', 'Back to the start of the game'], ['key', 'Hold a key down'], ['touch', 'Arrange touch controls']]
const WHEN: [string, string][] = [['', 'Only when asked for'], ['open', 'When the game opens'], ['start', 'At the start of every scene'], ['win', 'When the game is won'], ['lose', 'When the game is lost']]

/** A colour that can be see-through. */
function Ink({ id, label, value, d, onChange, none = true }: { id: string; label: string; value: unknown; d: string; onChange: (v: string | undefined) => void; none?: boolean }) {
  const v = typeof value === 'string' && value ? value : d, rgb = /^#[0-9a-f]{6}/i.test(v) ? v.slice(0, 7) : '#ffffff', a = v.length === 9 ? parseInt(v.slice(7), 16) / 255 : 1
  const join = (c: string, k: number) => c + (k < 0.997 ? Math.round(k * 255).toString(16).padStart(2, '0') : '')
  return (
    <div className="field ink"><label htmlFor={id}>{label}</label>
      <input type="range" aria-label={`${label}: how solid`} title="See-through to solid" min={0} max={1} step={0.01} value={v ? a : 1} disabled={!v} style={{ '--p': `${a * 100}%` } as CSSProperties} onChange={(e) => onChange(join(rgb, +e.target.value))} />
      <span className="colour">{none && !!v && <button aria-label={`Remove ${label}`} title="None" onClick={() => onChange(undefined)}><Icon name="close" size={14} /></button>}<input id={id} type="color" className={v ? '' : 'unset'} value={rgb} onChange={(e) => onChange(join(e.target.value, v ? a : 1))} /></span>
    </div>
  )
}
function Name({ value, onDone, id }: { value: string; onDone: (v: string) => void; id: string }) {
  const [t, set] = useState<string | null>(null)
  return <input id={id} aria-label="Name" value={t ?? value} onChange={(e) => set(e.target.value)} onBlur={() => { if (t !== null) onDone(t); set(null) }} onKeyDown={(e) => { if (e.key === 'Enter') e.currentTarget.blur() }} />
}
const Tiles = ({ label, children }: { label: string; children: ReactNode }) => <div className="field tall"><label>{label}</label><div className="pictograms" role="group" aria-label={label}>{children}</div></div>

export function ScreenInspector() {
  const s = useScreen(), picked = useStudio((k) => k.picked), project = useStudio((k) => k.project)
  if (!s) return <div className="inspector scroll"><p className="hint">Screens are menus and displays that lie over the game. Each game can have as many as it needs.</p></div>
  const all = s.items.filter((i) => picked.includes(i.id))
  return all.length ? <Item key={s.id + picked.join()} all={all} /> : <Screen key={s.id} s={s} scenes={project.scenes} />
}
function Screen({ s, scenes }: { s: UiScreen; scenes: { id: string; name: string }[] }) {
  const set = (k: string) => (v: unknown) => editUi(k + s.id, (q) => { const n = { ...q, [k]: v } as Record<string, unknown>; if (v === '' || v === undefined || v === false || v === 0) delete n[k]; return n as unknown as UiScreen })
  const row = (f: Field) => <Row key={f.k} field={f} id={'screen-' + f.k} value={(s as unknown as Record<string, unknown>)[f.k]} onChange={set(f.k)} />
  const project = useStudio((k) => k.project), now = styleOf(project).id
  return (
    <div className="inspector scroll">
      <div className="title"><Name id="screen-name" value={s.name} onDone={(v) => renameScreen(s.id, v)} /></div>
      <Group name="Opens" icon="screen">
        {row(one('when', 'When', '', WHEN))}
        {row(one('key', 'Key', '', [['', 'None'], ['escape', 'escape'], ['tab', 'tab'], ...CHOICES.key.filter((k) => k !== 'mouse').map((k): [string, string] => [k, k])], 'Opens and closes it'))}
        {scenes.length > 1 && row(one('scene', 'Only in', '', [['', 'Every scene'], ...scenes.map((c): [string, string] => [c.id, c.name])]))}
        {s.when !== 'win' && s.when !== 'lose' && row(yes('pause', 'Game waits', 'The game stands still while this screen is open, and nothing below it can be tapped'))}
      </Group>
      <Group name="Looks" icon="image">
        <Ink id="screen-back" label="Backdrop" value={s.back} d="" onChange={set('back')} />
        {row(one('anim', 'Comes in', 'none', ANIM))}
        {!!s.anim && s.anim !== 'none' && row(num('stagger', 'One by one', 0, 0, 0.3, 0.01, 'Seconds between one item and the next'))}
      </Group>
      <Group name="Style" icon="spark">
        <div className="styles">{STYLES.map((t) => <button key={t.id} aria-pressed={now === t.id} onClick={() => wear(t.id, false)}><span style={{ background: t.swatch[0] }}><i style={{ background: t.swatch[1] }} /><i style={{ background: t.swatch[2] }} /></span>{t.name}</button>)}</div>
        <button onClick={() => wear(now, true)}>Use this style on all screens</button>
      </Group>
    </div>
  )
}
function Item({ all }: { all: UiItem[] }) {
  const i = all[0], many = all.length > 1, ids = all.map((k) => k.id), project = useStudio((k) => k.project), here = useScreen()!, input = useRef<HTMLTextAreaElement>(null), file = useRef<HTMLInputElement>(null)
  const each = (t: UiType[]) => all.every((k) => t.includes(k.type))
  const set = (k: string, d?: unknown) => (v: unknown) => editItems(k, ids, (q) => ({ ...q, [k]: v === d || v === '' ? undefined : v }) as UiItem)
  const row = (f: Field, more?: (v: unknown) => void) => <Row key={f.k} field={f} id={'ui-' + f.k} value={i[f.k]} onChange={more ?? set(f.k, 'd' in f ? f.d : undefined)} />
  const sounds: [string, string][] = [['none', 'None'], ...useChoices('sound')]
  const screens = (project.screens ?? []).map((s): [string, string] => [s.id, s.name]), values = valueNames(project)
  const has = !!i.text || each(['text', 'button', 'panel', 'bar', 'dial', 'switch', 'slider']), [ax, ay] = anchor(i.pin), size = shown
  const insert = (v: string) => { const t = input.current, a = t?.selectionStart ?? 0, now = String(i.text ?? ''); set('text')(now.slice(0, a) + `{${v}}` + now.slice(t?.selectionEnd ?? a)) }
  const to = { show: screens.filter((k) => k[0] !== here.id), swap: screens.filter((k) => k[0] !== here.id), scene: project.scenes.map((c): [string, string] => [c.id, c.name]), key: CHOICES.key.filter((k) => k !== 'mouse').concat('escape', 'e', 'f').filter((k, n, l) => l.indexOf(k) === n).map((k): [string, string] => [k, k]) }[i.do ?? '']
  const place = (k: 'x' | 'y', label: string, flip: boolean) => <Num id={'ui-' + k} axis={k} label={label} step={1} value={flip ? -i[k] : i[k]} onChange={(v) => editItems(k, ids, (q) => ({ ...q, [k]: flip ? -v : v }))} />
  return (
    <div className="inspector scroll">
      <div className="title">{many ? <h2>{all.length} things</h2> : <Name id="ui-name" value={i.name} onDone={(v) => renameItem(i.id, v)} />}</div>
      {each(['button', 'switch', 'slider']) && <Group name={each(['button']) ? 'When clicked' : 'What it does'} icon="blocks">
        {each(['button']) && <>
          {row(one('do', 'Does', '', DO), (v) => editItems('', ids, (q) => ({ ...q, do: (v as string) || undefined, to: v === 'key' ? 'space' : undefined, ...(v === 'key' ? { sound: 'none' } : {}) })))}
          {to && row(one('to', i.do === 'key' ? 'Key' : 'Which', '', [...(i.do === 'key' ? [] : [['', 'Choose…'] as [string, string]]), ...to]))}
          {row(one('sound', 'Sound', 'click', sounds))}
        </>}
        {!many && <button onClick={() => program(i)}><Icon name="blocks" size={16} />Program it with blocks</button>}
      </Group>}
      {has && <Group name="Words" icon="text">
        <div className="field tall"><textarea ref={input} id="ui-text" aria-label="Words" rows={2} value={String(i.text ?? '')} onChange={(e) => set('text')(e.target.value)} /></div>
        <div className="field"><label htmlFor="ui-insert" title="Words in curly brackets become numbers while playing">Put in a value</label><select id="ui-insert" value="" onChange={(e) => { if (e.target.value) insert(e.target.value) }}><option value="">Choose…</option>{values.map(([k, l]) => <option key={k} value={k}>{l}</option>)}<option value="title">Words of win or lose</option></select></div>
        {row(num('size', 'Size', 32, 12, 160))}
        <Ink id="ui-color" label="Colour" value={i.color} d="#ffffff" none={false} onChange={set('color')} />
        {row(num('bold', 'Bold', 0.4, 0, 1, 0.05))}{row(num('outline', 'Shadow', 0, 0, 1, 0.05))}
        {each(['text', 'button', 'panel', 'bar']) && row(one('align', 'Side', 'center', [['left', 'Left'], ['center', 'Middle'], ['right', 'Right']]))}
      </Group>}
      {each(['text', 'button', 'image', 'bar', 'dial']) && <Group name="Icon" icon="star">
        <Tiles label={each(['bar']) ? 'For bars in pieces' : 'Icon'}>{['', ...Object.keys(PICTOGRAMS)].map((k) => <button key={k} aria-label={k || 'No icon'} title={k || 'No icon'} aria-pressed={(i.icon ?? '') === k} onClick={() => set('icon')(k)}><Icon name={k ? 'pic:' + k : 'close'} size={20} /></button>)}</Tiles>
        {each(['text']) && !!i.icon && <Ink id="ui-line-icon" label="Icon colour" value={i.line} d="#ffffff" none={false} onChange={set('line')} />}
      </Group>}
      {each(['image', 'button', 'panel']) && <Group name="Picture" icon="image">
        {row(one('image', 'Picture', '', 'image'))}
        {!!i.image && row(one('fit', 'Fits', 'fit', [['fit', 'All of it'], ['fill', 'Fill the box'], ['stretch', 'Stretch']]))}
        {each(['image']) && <Ink id="ui-tint" label="Tint" value={i.color} d="#ffffff" none={false} onChange={set('color')} />}
        <button onClick={() => file.current!.click()}><Icon name="import" size={16} />Import a picture</button>
        <input ref={file} id="ui-import" type="file" hidden accept=".png,.jpg,.jpeg,.webp" onChange={async (e) => { const f = [...e.target.files!], n = useStudio.getState().project.assets.length; e.target.value = ''; await importFiles(f); const a = useStudio.getState().project.assets.slice(n).find((k) => k.type === 'image'); if (a) set('image')(a.id) }} />
      </Group>}
      {each(['bar', 'dial', 'switch', 'slider']) && <Group name="Value" icon="tune">
        <div className="field"><label htmlFor="ui-from" title="The game value it shows. Switches and sliders also change it. Scripts read and set it by this name">Shows</label><input id="ui-from" list="ui-values" placeholder="nothing yet" value={String(i.from ?? '')} onChange={(e) => set('from')(e.target.value)} /><datalist id="ui-values">{values.map(([k, l]) => <option key={k} value={k}>{l}</option>)}</datalist></div>
        {each(['switch']) ? row(yes('value', 'On at first'), (v) => set('value')(v ? 1 : 0)) : <>{row(num('value', 'At first', 0.7, undefined, undefined, 0.1))}{row(num('min', 'Empty at', 0, undefined, undefined, 1))}{row(num('max', 'Full at', 1, undefined, undefined, 1))}</>}
        {each(['slider']) && row(num('step', 'Steps of', 0, undefined, undefined, 0.1, '0 for no steps'))}
        {each(['switch', 'slider']) && !!i.from && i.from !== 'volume' && i.from !== 'music' && row(yes('keep', 'Remember', 'Still set like this the next time the game is opened'))}
        {each(['bar']) && row(num('parts', 'Pieces', 1, 1, 20))}
        {each(['dial']) && <>{row(num('thick', 'Thickness', 14, 2, 80))}{row(num('sweep', 'Part of a circle', 1, 0.1, 1, 0.05))}</>}
      </Group>}
      {!each(['image']) && <Group name="Surface" icon="rounded">
        <Ink id="ui-fill" label="Colour" value={i.fill} d="" onChange={set('fill')} /><Ink id="ui-fill2" label="Below" value={i.fill2} d="" onChange={set('fill2')} />
        {!each(['dial', 'switch', 'slider']) && row(num('radius', 'Round corners', 0, 0, 80))}
        {each(['button']) && row(num('raise', 'Raised', 0, 0, 24))}
        {!each(['slider']) && <>{row(num('edge', 'Edge', 0, 0, 20))}{!!i.edge && <Ink id="ui-line" label="Edge colour" value={i.line} d="#ffffff" none={false} onChange={set('line')} />}</>}
        {each(['button', 'panel', 'bar', 'text']) && <>{row(num('shadow', 'Shadow', 0, 0, 1, 0.05))}{row(num('glow', 'Glow', 0, 0, 1, 0.05))}</>}
      </Group>}
      <Group name="Place" icon="move">
        <div className="field"><label title="It keeps its distance from here on every display">Pinned to</label><div className="pins" role="group" aria-label="Pinned to">{['tl', 't', 'tr', 'l', 'c', 'r', 'bl', 'b', 'br'].map((k) => <button key={k} aria-label={k} aria-pressed={i.pin === k} onClick={() => editItems('', ids, (q) => ({ ...placed(q, rectOf(q, size), size, k), fixed: true }))} />)}</div></div>
        {i.fixed && <button className="link" onClick={() => editItems('', ids, (q) => { const n = { ...q, fixed: undefined }; return placed(n, rectOf(n, size), size, pinFor(n, here.items.map((k) => (k.id === q.id ? n : k)), size)) })}>Pin by itself again</button>}
        <div className="field vec two"><label>Distance</label>{place('x', 'Distance sideways', ax === 1 && !i.fillW)}{place('y', 'Distance up and down', ay === 1 && !i.fillH)}</div>
        <div className="field vec two"><label>Size</label>{(['w', 'h'] as const).map((k) => <Num key={k} id={'ui-' + k} axis={k} label={k === 'w' ? 'Width' : 'Height'} step={1} min={4} value={i[k]} onChange={(v) => editItems(k, ids, (q) => ({ ...q, [k]: v }))} />)}</div>
        {row(yes('fillW', 'Full width'), (v) => editItems('', ids, (q) => { const r = rectOf(q, size); return v ? { ...q, fillW: true, x: 0 } : placed({ ...q, fillW: undefined }, { ...r, w: q.w, x: (size.w - q.w) / 2 }, size) }))}
        {row(yes('fillH', 'Full height'), (v) => editItems('', ids, (q) => { const r = rectOf(q, size); return v ? { ...q, fillH: true, y: 0 } : placed({ ...q, fillH: undefined }, { ...r, h: q.h, y: (size.h - q.h) / 2 }, size) }))}
        {each(['panel']) && row(yes('carry', 'Takes along', 'What lies on this box moves with it', true), (v) => set('carry')(v ? undefined : false))}
        {row(num('turn', 'Turned', 0, -180, 180))}{row(num('slant', 'Slanted', 0, -0.5, 0.5, 0.01))}{row(num('opacity', 'Opacity', 1, 0, 1, 0.01))}
      </Group>
      <Group name="Motion" icon="film">
        {row(one('anim', 'Comes in', '', [['', 'Like the screen'], ...ANIM]))}{row(num('delay', 'Waits', 0, 0, 3, 0.05, 'Seconds before it comes in'))}{row(one('idle', 'Keeps moving', '', IDLE))}
        <button onClick={() => showScreens(false, true)}><Icon name="play" size={15} />Show the animation</button>
      </Group>
      <Group name="At first" icon="eye">{row(yes('hidden', 'Hidden', 'Until a script shows it'))}{each(['button', 'switch', 'slider']) && row(yes('off', 'Greyed out', 'Until a script enables it'))}</Group>
    </div>
  )
}
