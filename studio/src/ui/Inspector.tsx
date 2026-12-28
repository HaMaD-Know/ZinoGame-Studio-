import { useRef, useState, type ReactNode } from 'react'
import { LOOK, PARTS, WORLD, type Field } from '../fields'
import { CHOICES } from '../blocks/defs.ts'
import { addScript, edit, editScene, editSelected, host, openFile, sceneOf, toast, useStudio } from '../store'
import type { Obj, Part, V3 } from '../types'
import { READY, READY_BOT } from '../clips'
import { addClip, open as openClip, removeClip } from '../timeline'
import { Icon } from './Icon'

/** A number you can type, or change by dragging sideways on its label. */
export function Num({ value, onChange, step = 0.1, min, max, label, id, axis }: { value: number; onChange: (v: number) => void; step?: number; min?: number; max?: number; label: string; id: string; axis?: string }) {
  const [text, setText] = useState<string | null>(null), drag = useRef<{ x: number; v: number } | null>(null)
  const fix = (v: number) => { let k = Math.round(v / step) * step; if (min !== undefined) k = Math.max(min, k); if (max !== undefined) k = Math.min(max, k); return +k.toFixed(5) }
  const commit = () => { if (text === null) return; const v = Number(text.replace(',', '.')); if (text.trim() && Number.isFinite(v)) onChange(Math.min(max ?? Infinity, Math.max(min ?? -Infinity, v))); setText(null) }
  return (
    <span className={'num ' + (axis ?? '')}>
      {axis && <b onPointerDown={(e) => { drag.current = { x: e.clientX, v: value }; e.currentTarget.setPointerCapture(e.pointerId) }} onPointerMove={(e) => { const d = drag.current; if (d) onChange(fix(d.v + Math.round((e.clientX - d.x) / 3) * step)) }} onPointerUp={() => (drag.current = null)} onPointerCancel={() => (drag.current = null)}>{axis.toUpperCase()}</b>}
      <input id={id} aria-label={label} inputMode="decimal" value={text ?? String(+value.toFixed(3))} onFocus={(e) => { setText(String(+value.toFixed(4))); const t = e.target; setTimeout(() => t.select()) }} onChange={(e) => setText(e.target.value)} onBlur={commit}
        onKeyDown={(e) => { if (e.key === 'Enter') e.currentTarget.blur(); else if (e.key === 'Escape') { setText(null); e.currentTarget.blur() } else if (e.key === 'ArrowUp' || e.key === 'ArrowDown') { e.preventDefault(); const v = fix(value + (e.key === 'ArrowUp' ? 1 : -1) * step * (e.shiftKey ? 10 : 1)); onChange(v); setText(String(v)) } }} />
    </span>
  )
}
const nice = (s: string) => (s === 'scifi' ? 'Sci-fi' : s === 'none' ? 'Plain' : s[0].toUpperCase() + s.slice(1).replace(/(\D)(\d)$/, '$1 $2'))
export function useChoices(of: string | [string, string][]): [string, string][] {
  const p = useStudio((s) => s.project), names = useStudio((s) => s.names), objects = useStudio((s) => sceneOf(s).objects)
  if (typeof of !== 'string') return of
  const own = (t: string): [string, string][] => p.assets.filter((a) => a.type === t).map((a) => [t === 'sound' ? a.name : a.id, a.name])
  switch (of) {
    case 'image': return [['', 'None'], ...own('image')]
    case 'shader': return [['', 'None'], ...p.shaders.map((s): [string, string] => [s.id, s.name])]
    case 'sound': return [...own('sound'), ...(names.sounds ?? CHOICES.sound).map((n): [string, string] => [n, nice(n)])]
    case 'music': return [['', 'None'], ...(names.music ?? CHOICES.song).map((n): [string, string] => [n, nice(n)])]
    case 'object': return [['', 'None'], ...objects.map((o): [string, string] => [o.name, o.name])]
    case 'particles': return (names.particles ?? CHOICES.effect).filter((n) => n !== 'none').map((n) => [n, nice(n)])
    case 'pattern': return (names.patterns ?? CHOICES.pattern).map((n) => [n, nice(n)])
    case 'shape': return (names.shapes ?? CHOICES.shape).map((n) => [n, nice(n)])
  }
  return []
}
type RoadPoint = number[] | ({ p: number[]; width?: number } & Record<string, unknown>)
/** The points of a road as lines of numbers. Bridges, tunnels and the like stay with their line. */
function Points({ value, onChange, id, label }: { value: unknown; onChange: (v: unknown) => void; id: string; label: ReactNode }) {
  const list = (Array.isArray(value) ? value : []) as RoadPoint[]
  const text = list.map((q) => (Array.isArray(q) ? q : [...q.p, ...(q.width ? [q.width] : [])]).join(', ')).join('\n')
  const [draft, setDraft] = useState<string | null>(null)
  const done = () => {
    if (draft === null || draft === text) return setDraft(null)
    const rows = draft.split('\n').map((l) => (l.match(/-?\d+(\.\d+)?/g) ?? []).map(Number)).filter((r) => r.length >= 3)
    if (rows.length > 1) onChange(rows.map((r, i) => { const old = list[i]; return old && !Array.isArray(old) ? { ...old, p: r.slice(0, 3), ...(r[3] ? { width: r[3] } : { width: undefined }) } : r.slice(0, 4) }))
    setDraft(null)
  }
  return <div className="field tall">{label}<textarea id={id} rows={Math.min(12, Math.max(3, list.length))} spellCheck={false} value={draft ?? text} onChange={(e) => setDraft(e.target.value)} onBlur={done} /></div>
}
export function Row({ field: f, value, onChange, id }: { field: Field; value: unknown; onChange: (v: unknown) => void; id: string }) {
  const options = useChoices(f.t === 'pick' ? f.of : [])
  const label = <label htmlFor={id} title={f.tip}>{f.label}</label>
  switch (f.t) {
    case 'num': {
      const v = typeof value === 'number' ? value : f.d
      if (!f.slider) return <div className="field">{label}<Num id={id} label={f.label} value={v} step={f.step} min={f.min} max={f.max} onChange={onChange} /></div>
      return <div className="field slide">{label}<input type="range" aria-label={f.label} min={f.min} max={f.max} step={f.step} value={v} style={{ '--p': `${((Math.min(f.max!, Math.max(f.min!, v)) - f.min!) / (f.max! - f.min!)) * 100}%` } as React.CSSProperties} onChange={(e) => onChange(+e.target.value)} onDoubleClick={() => onChange(f.d)} /><Num id={id} label={f.label} value={v} step={f.step} onChange={onChange} /></div>
    }
    case 'bool': return <div className="field">{label}<input id={id} type="checkbox" checked={typeof value === 'boolean' ? value : f.d} onChange={(e) => onChange(e.target.checked)} /></div>
    case 'color': {
      const v = typeof value === 'string' && value ? value : f.d
      return <div className="field">{label}<span className="colour">{v !== f.d && f.d === '' && <button aria-label={`Remove ${f.label}`} onClick={() => onChange('')}><Icon name="close" size={14} /></button>}<input id={id} type="color" value={/^#[0-9a-f]{6}$/i.test(v) ? v : '#ffffff'} className={v ? '' : 'unset'} onChange={(e) => onChange(e.target.value)} /></span></div>
    }
    case 'pick': {
      const v = String(value ?? f.d)
      return <div className="field">{label}<select id={id} value={v} onChange={(e) => onChange(e.target.value)}>{!options.some((o) => o[0] === v) && <option value={v}>{v ? `${v} (missing)` : 'None'}</option>}{options.map(([k, l]) => <option key={k} value={k}>{l}</option>)}</select></div>
    }
    case 'points': return <Points value={value} onChange={onChange} id={id} label={label} />
    case 'text': return <div className="field tall">{label}{f.long ? <textarea id={id} rows={2} value={String(value ?? f.d)} onChange={(e) => onChange(e.target.value)} /> : <input id={id} value={String(value ?? f.d)} onChange={(e) => onChange(e.target.value)} />}</div>
  }
}
/** Stores a value, or drops it when it equals the engine's default. */
const put = (part: Part | undefined, f: Field, v: unknown): Part => { const n = { ...part }; if (v === f.d || (f.t === 'color' && v === '')) delete n[f.k]; else n[f.k] = v; return n }

const shut = new Set<string>(['Picture', 'Air'])
export function Group({ name, icon, children, onRemove }: { name: string; icon?: string; children: ReactNode; onRemove?: () => void }) {
  const [, again] = useState(0), closed = shut.has(name)
  return (
    <section className="group">
      <header><button aria-expanded={!closed} onClick={() => { if (!shut.delete(name)) shut.add(name); again((n) => n + 1) }}>{icon && <Icon name={icon} size={17} />}<span>{name}</span><Icon name={closed ? 'right' : 'down'} size={14} /></button>{onRemove && <button aria-label={`Remove ${name}`} title={`Remove ${name}`} onClick={onRemove}><Icon name="close" size={15} /></button>}</header>
      {!closed && <div>{children}</div>}
    </section>
  )
}

export function Inspector() {
  const objects = useStudio((s) => sceneOf(s).objects), selected = useStudio((s) => s.selected), live = useStudio((s) => s.live)
  const list = objects.filter((o) => selected.includes(o.id))
  if (!list.length) return <World />
  const o = list[0], many = list.length > 1
  const at = live[o.id] ?? o
  const vec = (key: 'pos' | 'rot' | 'scale', label: string, d: V3, step: number) => (
    <div className="field vec"><label>{label}</label>{([0, 1, 2] as const).map((i) => {
      const cur = ((at as Obj)[key] ?? d) as V3
      return <Num key={i} id={`${key}-${'xyz'[i]}`} axis={'xyz'[i]} label={`${label} ${'xyz'[i]}`} step={step} value={cur[i]} onChange={(v) => editSelected(key, (k) => { const n = [...(k[key] ?? d)] as V3; n[i] = key === 'scale' && !v ? 0.01 : v; return { ...k, [key]: n } })} />
    })}</div>
  )
  const solid = !!o.shape || !!o.terrain
  return (
    <div className="inspector scroll" key={o.id}>
      <div className="title">
        <input id="object-name" aria-label="Name" value={many ? `${list.length} objects` : o.name} disabled={many} onChange={(e) => editSelected('name', (k) => ({ ...k, name: e.target.value }))} />
      </div>
      <Group name="Place" icon="move">
        {vec('pos', 'Position', [0, 0, 0], 0.1)}{vec('rot', 'Rotation', [0, 0, 0], 5)}{vec('scale', 'Size', [1, 1, 1], 0.1)}
        <div className="field"><label htmlFor="tag" title="Scripts can find things by tag">Tag</label><input id="tag" value={o.tag ?? ''} placeholder="none" onChange={(e) => editSelected('tag', (k) => ({ ...k, tag: e.target.value || undefined }))} /></div>
        <div className="field"><label htmlFor="locked" title="Can't be picked by tapping it in the scene">Locked</label><input id="locked" type="checkbox" checked={!!o.locked} onChange={(e) => editSelected('', (k) => ({ ...k, locked: e.target.checked || undefined }))} /></div>
      </Group>
      <Scripts o={o} />
      {(solid || o.shape !== undefined) && <Look o={o} />}
      {!many && !o.terrain && !o.water && !o.scatter && <Animations o={o} />}
      {PARTS.map((p) => o[p.key as 'body'] && (
        <Group key={p.key} name={p.name} icon={p.icon} onRemove={() => editSelected('', (k) => ({ ...k, [p.key]: undefined }))}>
          {p.key === 'terrain' && <Sculpt />}
          {p.fields.map((f) => <Row key={f.k} id={`${p.key}-${f.k}`} field={f} value={(o[p.key as 'body'] as Part)[f.k]} onChange={(v) => { editSelected(p.key + f.k, (k) => (k[p.key as 'body'] ? { ...k, [p.key]: put(k[p.key as 'body'], f, v) } : k)); if (p.key === 'sound' && f.k === 'name') host?.command('sound', { name: v }) }} />)}
        </Group>
      ))}
      <Group name="Add a part" icon="plus">
        <div className="tiles small">
          {!o.shape && !o.terrain && !o.water && !o.scatter && <button onClick={() => editSelected('', (k) => ({ ...k, shape: 'cube' }))}><Icon name="cube" /><span>Shape</span></button>}
          {PARTS.filter((p) => !o[p.key as 'body']).map((p) => <button key={p.key} title={p.tip} onClick={() => { shut.delete(p.name); editSelected('', (k) => ({ ...k, [p.key]: {} })) }}><Icon name={p.icon} /><span>{p.name}</span></button>)}
        </div>
      </Group>
    </div>
  )
}
function Look({ o }: { o: Obj }) {
  const shapes = useChoices('shape'), assets = useStudio((s) => s.project.assets), params = (o.mat?.params as number[]) ?? [0, 0, 0, 0]
  const tree = /^tree:(\d+):(\d+)$/.exec(o.shape ?? '')
  return (
    <Group name="Look" icon="shader">
      {!o.terrain && <div className="field"><label htmlFor="shape">Shape</label><select id="shape" value={o.shape ?? ''} onChange={(e) => editSelected('', (k) => ({ ...k, shape: e.target.value || undefined }))}>
        <option value="">None</option>{shapes.map(([k, l]) => <option key={k} value={k}>{l}</option>)}<option value="bot">Bot</option><option value="car">Car</option>{['Tree', 'Pine', 'Palm', 'Bush'].map((l, i) => <option key={l} value={tree && +tree[1] === i ? o.shape : `tree:${i}:3`}>{l}</option>)}{assets.filter((a) => a.type === 'model').map((a) => <option key={a.id} value={'model:' + a.id}>{a.name}</option>)}
      </select></div>}
      {tree && <Row id="tree-seed" field={{ k: 'seed', label: 'Variation', t: 'num', d: 3, step: 1, min: 0 }} value={+tree[2]} onChange={(v) => editSelected('seed', (k) => ({ ...k, shape: `tree:${tree[1]}:${Math.max(0, Math.round(Number(v)))}` }))} />}
      {LOOK.map((f) => <Row key={f.k} id={'mat-' + f.k} field={f} value={o.mat?.[f.k]} onChange={(v) => editSelected('mat' + f.k, (k) => ({ ...k, mat: put(k.mat, f, v) }))} />)}
      {!!o.mat?.shader && [0, 1, 2, 3].map((i) => <Row key={i} id={'param-' + i} field={{ k: '', label: `Shader value ${i + 1}`, t: 'num', d: 0, min: 0, max: 1, step: 0.01, slider: true }} value={params[i]} onChange={(v) => editSelected('param' + i, (k) => { const n = [...((k.mat?.params as number[]) ?? [0, 0, 0, 0])]; n[i] = Number(v); return { ...k, mat: { ...k.mat, params: n } } })} />)}
      <div className="field"><label htmlFor="shadow">Casts a shadow</label><input id="shadow" type="checkbox" checked={o.shadow !== false} onChange={(e) => editSelected('', (k) => ({ ...k, shadow: e.target.checked ? undefined : false }))} /></div>
    </Group>
  )
}
function Animations({ o }: { o: Obj }) {
  const model = useStudio((s) => s.project.assets.find((a) => 'model:' + a.id === o.shape)), built = o.shape === 'bot' ? ['wave', 'dance', 'cheer', 'sit'] : model?.anims ?? [], own = o.clips?.map((c) => c.name) ?? []
  return (
    <Group name="Animations" icon="film">
      {own.map((n) => <div className="script" key={n}><button onClick={() => openClip(o.id, n)}><Icon name="film" size={17} /><span>{n}</span></button><button aria-label={`Remove ${n}`} title="Remove" onClick={() => removeClip(o, n)}><Icon name="close" size={14} /></button></div>)}
      {own.length + built.length > 0 && <Row id="anim" field={{ k: 'anim', label: 'At the start', t: 'pick', d: '', of: [['', built.length ? 'Automatic' : 'None'], ...own.map((a): [string, string] => [a, a]), ...built.map((a): [string, string] => [a, nice(a)])] }} value={o.anim} onChange={(v) => editSelected('', (k) => ({ ...k, anim: (v as string) || undefined }))} />}
      <div className="row wrap">
        <button onClick={() => addClip(o)}><Icon name="plus" size={16} />New</button>
        <select id="ready-clip" aria-label="Ready-made animation" value="" onChange={(e) => addClip(o, e.target.value)}><option value="">Ready-made…</option>{[...(o.shape === 'bot' ? READY_BOT : []), ...READY].map((c) => <option key={c.name}>{c.name}</option>)}</select>
      </div>
    </Group>
  )
}
function Scripts({ o }: { o: Obj }) {
  const scripts = useStudio((s) => s.project.scripts), problems = useStudio((s) => s.problems), selected = useStudio((s) => s.selected), mine = o.scripts ?? []
  return (
    <Group name="Scripts" icon="blocks">
      {mine.map((id) => { const s = scripts.find((k) => k.id === id); return s && <div className="script" key={id}><button onClick={() => openFile(id)}><Icon name={s.mode === 'blocks' ? 'blocks' : 'code'} size={17} /><span>{s.name}</span>{problems[id]?.length ? <em>mistake</em> : null}</button><button aria-label={`Take ${s.name} off`} title="Take off" onClick={() => editSelected('', (k) => ({ ...k, scripts: k.scripts?.filter((i) => i !== id) }))}><Icon name="close" size={15} /></button></div> })}
      <div className="row wrap">
        <button onClick={() => addScript('blocks', o.name + ' script', selected)}><Icon name="blocks" size={17} />New blocks</button>
        <button onClick={() => addScript('cpp', o.name + ' script', selected)}><Icon name="code" size={17} />New C++</button>
        {scripts.some((s) => !mine.includes(s.id)) && <select id="attach-script" aria-label="Use another script" value="" onChange={(e) => editSelected('', (k) => ({ ...k, scripts: [...new Set([...(k.scripts ?? []), e.target.value])] }))}><option value="">Use another…</option>{scripts.filter((s) => !mine.includes(s.id)).map((s) => <option key={s.id} value={s.id}>{s.name}</option>)}</select>}
      </div>
    </Group>
  )
}
function Sculpt() {
  const tool = useStudio((s) => s.tool), b = useStudio((s) => s.brush), set = (c: object) => useStudio.setState({ brush: { ...b, ...c }, tool: 'sculpt' })
  return (
    <div className="sculpt">
      <div className="seg" role="group" aria-label="Sculpt">{['Raise', 'Lower', 'Smooth', 'Flatten'].map((l, i) => <button key={l} aria-pressed={tool === 'sculpt' && b.mode === i} onClick={() => (tool === 'sculpt' && b.mode === i ? useStudio.setState({ tool: 'move' }) : set({ mode: i }))}>{l}</button>)}</div>
      {tool === 'sculpt' && <><Row id="brush-size" field={{ k: '', label: 'Brush size', t: 'num', d: 8, min: 1, max: 50, step: 0.5, slider: true }} value={b.size} onChange={(v) => set({ size: v })} /><Row id="brush-power" field={{ k: '', label: 'Strength', t: 'num', d: 0.5, min: 0.05, max: 1, step: 0.05, slider: true }} value={b.power} onChange={(v) => set({ power: v })} /><p className="hint">Drag over the ground. Two fingers or the right mouse button turn the camera.</p></>}
    </div>
  )
}
const MOODS: [string, Record<string, unknown>][] = [
  ['Morning', { time: 8, clouds: 0.4, haze: 1.6, warmth: 0.1 }], ['Noon', { time: 12.5, clouds: 0.35 }], ['Sunset', { time: 18.1, clouds: 0.5, haze: 2.4, fog: 0.008, warmth: 0.15 }], ['Night', { time: 23, clouds: 0.2, exposure: 0.8, bloom: 0.12 }], ['Storm', { time: 14, clouds: 0.95, cloudDensity: 2, fog: 0.018, wind: 1.6, saturation: 0.8 }], ['Misty', { time: 7, clouds: 0.6, fog: 0.035, haze: 3, shafts: 2 }],
]
function World() {
  const c = useStudio(sceneOf), settings = useStudio((s) => s.project.settings), first = useStudio((s) => s.project.startScene) === c.id, many = useStudio((s) => s.project.scenes.length > 1)
  const music = (change: object) => edit('settings', (p) => ({ ...p, settings: { ...p.settings, ...change } }))
  return (
    <div className="inspector scroll">
      <div className="title"><h2>World: {c.name}</h2></div>
      <div className="moods">{MOODS.map(([n, env]) => <button key={n} onClick={() => editScene('', (s) => ({ ...s, env: { ...(s.env.gravity !== undefined && { gravity: s.env.gravity }), ...(s.env.azimuth !== undefined && { azimuth: s.env.azimuth }), ...env } }))}>{n}</button>)}</div>
      {WORLD.map((g) => <Group key={g.name} name={g.name}>{g.fields.map((f) => <Row key={f.k} id={'env-' + f.k} field={f} value={c.env[f.k]} onChange={(v) => { if (f.k === 'rays' && v && useStudio.getState().quality < 2) toast('Ray tracing shows with High or Ultra graphics. Choose that in the menu at the top left.'); editScene('env' + f.k, (s) => ({ ...s, env: put(s.env, f, f.k === 'tone' ? Number(v) : v) })) }} />)}</Group>)}
      <Group name="Game">
        <Row id="music" field={{ k: 'music', label: 'Music', t: 'pick', d: '', of: 'music' }} value={settings.music} onChange={(v) => { music({ music: v || undefined }); host?.command('music', { name: v, volume: settings.musicVolume ?? 0.5 }) }} />
        <Row id="music-volume" field={{ k: 'musicVolume', label: 'Music volume', t: 'num', d: 0.5, min: 0, max: 1, step: 0.01, slider: true }} value={settings.musicVolume} onChange={(v) => music({ musicVolume: v })} />
        {many && <div className="field"><label htmlFor="first-scene">Game starts here</label><input id="first-scene" type="checkbox" checked={first} disabled={first} onChange={() => edit('', (p) => ({ ...p, startScene: c.id }))} /></div>}
      </Group>
      <p className="hint">Tap an object to change it. Nothing selected shows the world.</p>
    </div>
  )
}
