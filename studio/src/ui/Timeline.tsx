/** The strip under the scene where animations are made. */
import { useRef, useState } from 'react'
import { EASES } from '../clips'
import { sceneOf, useStudio } from '../store'
import { changeKey, close, editClip, open, openClip, partsOf, patch, pickBone, removeKey, removeTrack, renameClip, sample, seek, setKey, togglePreview, useTimeline } from '../timeline'
import type { ClipProp, ClipTrack, Obj, V3 } from '../types'
import { ask } from './Dialogs'
import { Icon } from './Icon'
import { Num } from './Inspector'

const PROPS: Record<ClipProp, string> = { pos: 'Position', rot: 'Turn', scale: 'Size', color: 'Colour', glow: 'Glow', opacity: 'Opacity', light: 'Brightness', event: 'Message' }
const title = (t: ClipTrack) => (t.bone && t.prop === 'rot' ? t.bone : `${t.bone ?? t.to ?? ''} ${PROPS[t.prop]}`.trim())
const propsFor = (o: Obj | undefined): ClipProp[] => ['pos', 'rot', 'scale', ...(o?.shape || o?.text || o?.light ? ['color' as const] : []), ...(o?.shape ? ['glow' as const, 'opacity' as const] : []), ...(o?.light ? ['light' as const] : []), 'event']

export function Timeline() {
  const { open: t, bones } = useTimeline(), objects = useStudio((s) => sceneOf(s).objects)
  const o = objects.find((k) => k.id === t?.id), clip = openClip(o, t?.clip ?? '')
  const lanes = useRef<HTMLDivElement>(null), drag = useRef<{ track: number; i: number; moved: boolean } | null>(null)
  const [who, setWho] = useState(''), [what, setWhat] = useState<ClipProp>('pos')
  if (!t || !o || !clip) return null
  const len = clip.length, pc = (s: number) => `${(s / len) * 100}%`
  const at = (e: { clientX: number }) => { const r = lanes.current!.getBoundingClientRect(); return ((e.clientX - r.left) / r.width) * len }
  const step = [0.1, 0.25, 0.5, 1, 2, 5, 10, 30, 60].find((s) => len / s <= 12) ?? 120
  const parts = partsOf(o.id), target = who.startsWith('part:') ? parts.find((k) => k.name === who.slice(5)) : o, isBone = who.startsWith('bone:')
  const allowed: ClipProp[] = isBone ? ['rot', 'pos'] : propsFor(target), prop = allowed.includes(what) ? what : allowed[0]
  const track = t.key ? clip.tracks[t.key.track] : undefined, key = track?.keys[t.key!.i]
  const add = () => {
    const where: { to?: string; bone?: string; prop: ClipProp } = { prop, ...(isBone ? { bone: who.slice(5) } : target !== o && target ? { to: target.name } : {}) }
    const old = clip.tracks.find((k) => k.prop === prop && (k.to ?? '') === (where.to ?? '') && (k.bone ?? '') === (where.bone ?? ''))
    setKey(where, sample(old ?? { ...where, keys: [] }, t.time, clip.loop))
    if (isBone) pickBone(where.bone!)
  }
  const scrub = {
    onPointerDown: (e: React.PointerEvent) => { if (e.button) return; e.currentTarget.setPointerCapture(e.pointerId); if (t.running) togglePreview(); patch({ key: null }); seek(at(e), !e.shiftKey) },
    onPointerMove: (e: React.PointerEvent) => { if (e.currentTarget.hasPointerCapture(e.pointerId)) seek(at(e), !e.shiftKey) },
  }
  return (
    <section className="timeline" aria-label="Animation" onKeyDown={(e) => {
      if ((e.target as Element).matches('input, select')) return
      if ((e.key === 'Delete' || e.key === 'Backspace') && t.key) { e.preventDefault(); e.stopPropagation(); removeKey(t.key) }
      else if (e.key === 'ArrowLeft' || e.key === 'ArrowRight') { e.preventDefault(); seek(t.time + (e.key === 'ArrowLeft' ? -0.05 : 0.05)) }
    }}>
      <header>
        <button className="round" aria-label={t.running ? 'Pause animation' : 'Play animation'} title={t.running ? 'Pause' : 'Play'} onClick={togglePreview}><Icon name={t.running ? 'pause' : 'play'} size={18} /></button>
        <select id="clip-name" aria-label="Animation" value={t.clip} onChange={async (e) => { if (e.target.value !== '\n') return open(o.id, e.target.value); const n = await ask('Name of this animation', t.clip, 'Rename'); if (n) renameClip(n) }}>{o.clips!.map((c) => <option key={c.name}>{c.name}</option>)}<option value={'\n'}>Rename…</option></select>
        <output>{t.time.toFixed(2)} s</output>
        <span className="gap" />
        <label className="row" htmlFor="clip-length">Length<Num id="clip-length" label="Length in seconds" value={len} step={0.1} min={0.05} max={600} onChange={(v) => { editClip('length', (c) => ({ ...c, length: v })); if (t.time > v) seek(v) }} /></label>
        <label className="row" htmlFor="clip-loop">Repeat<input id="clip-loop" type="checkbox" checked={!!clip.loop} onChange={(e) => editClip('', (c) => ({ ...c, loop: e.target.checked || undefined }))} /></label>
        <button aria-label="Close animation" title="Close" onClick={close}><Icon name="close" size={17} /></button>
      </header>
      <div className="sheet scroll">
        <div className="heads">
          <div className="ruler" />
          {clip.tracks.map((k, n) => <div key={n} className={'lane' + (t.key?.track === n || (k.bone && k.bone === t.bone) ? ' on' : '')}><button className="name" onClick={() => { if (k.bone) pickBone(k.bone); else if (t.bone) pickBone('') }}>{title(k)}</button><button aria-label={`Remove ${title(k)}`} title="Remove" onClick={() => removeTrack(n)}><Icon name="close" size={13} /></button></div>)}
        </div>
        <div className="lanes">
          <div className="inner" ref={lanes}>
            <div className="ruler" {...scrub}><span>{Array.from({ length: Math.floor(len / step + 1e-6) + 1 }, (_, i) => +(i * step).toFixed(2)).map((s) => <i key={s} style={{ left: pc(s) }}>{s}</i>)}</span></div>
            {clip.tracks.map((k, n) => (
              <div key={n} className="lane" {...scrub} onDoubleClick={() => { const { to, bone, prop } = k; setKey({ to, bone, prop }, sample(k, useTimeline.getState().open!.time, clip.loop)) }}>
                {k.keys.map((q, i) => q.t <= len + 1e-3 && (
                  <button key={i} className={'key ' + (k.prop === 'event' ? 'event' : '')} aria-pressed={t.key?.track === n && t.key.i === i} aria-label={`${title(k)} at ${q.t} seconds`} style={{ left: pc(q.t), ...(k.prop === 'color' && { '--c': String(q.v) }) } as React.CSSProperties}
                    onDoubleClick={(e) => e.stopPropagation()}
                    onPointerDown={(e) => { e.stopPropagation(); if (e.button) return; e.currentTarget.setPointerCapture(e.pointerId); if (t.running) togglePreview(); drag.current = { track: n, i, moved: false }; seek(q.t, false); patch({ key: { track: n, i }, bone: k.bone ?? '' }); if (k.bone) useStudio.setState({ tool: 'rotate' }) }}
                    onPointerMove={(e) => { const d = drag.current; if (!d) return; const to = Math.min(len, Math.max(0, e.shiftKey ? at(e) : Math.round(at(e) / 0.05) * 0.05)), was = clip.tracks[d.track]?.keys[d.i]; if (was && Math.abs(to - was.t) > (d.moved ? 1e-3 : 0.02)) { d.moved = true; changeKey(d, { t: +to.toFixed(3) }, 'drag'); d.i = useTimeline.getState().open!.key!.i; seek(to, false) } }}
                    onPointerUp={() => { drag.current = null }} onPointerCancel={() => { drag.current = null }} />
                ))}
              </div>
            ))}
            {!clip.tracks.length && <p className="hint">{bones.length ? 'Drag the line above to a time, tap a white dot on the figure and turn it.' : 'Drag the line above to a time, then move, turn or resize the object in the scene.'}</p>}
            <div className="head" style={{ left: pc(Math.min(t.time, len)) }} />
          </div>
        </div>
      </div>
      <footer>
        {key && track ? <>
          <b>{title(track)}</b>
          {track.prop === 'event' ? <input id="key-text" aria-label="Message" value={String(key.v)} onChange={(e) => changeKey(t.key!, { v: e.target.value }, 'value')} />
            : track.prop === 'color' ? <input id="key-color" aria-label="Colour" type="color" value={String(key.v)} onChange={(e) => changeKey(t.key!, { v: e.target.value }, 'value')} />
            : Array.isArray(key.v) ? <span className="xyz">{(key.v as V3).map((v, i) => <Num key={i} id={'key-' + 'xyz'[i]} axis={'xyz'[i]} label={'xyz'[i]} step={track.prop === 'rot' ? 5 : 0.1} value={v} onChange={(n) => { const w = [...(key.v as V3)] as V3; w[i] = n; changeKey(t.key!, { v: w }, 'value' + i) }} />)}</span>
            : <Num id="key-n" label="Value" step={0.1} min={0} value={Number(key.v)} onChange={(n) => changeKey(t.key!, { v: n }, 'value')} />}
          {track.prop !== 'event' && <label className="row" htmlFor="key-ease">Then<select id="key-ease" value={key.ease ?? 'smooth'} onChange={(e) => changeKey(t.key!, { ease: e.target.value === 'smooth' ? undefined : e.target.value })}>{EASES.map(([v, l]) => <option key={v} value={v}>{l}</option>)}</select></label>}
          <button onClick={() => removeKey(t.key!)}><Icon name="trash" size={16} />Remove key</button>
        </> : <>
          <select id="track-who" aria-label="What to animate" value={who} onChange={(e) => { setWho(e.target.value); if (e.target.value.startsWith('bone:')) { setWhat('rot'); pickBone(e.target.value.slice(5)) } }}><option value="">{o.name}</option>{parts.map((p) => <option key={p.id} value={'part:' + p.name}>{p.name}</option>)}{bones.map((b) => <option key={b} value={'bone:' + b}>{b}</option>)}</select>
          <select id="track-prop" aria-label="Property" value={prop} onChange={(e) => setWhat(e.target.value as ClipProp)}>{allowed.map((p) => <option key={p} value={p}>{PROPS[p]}</option>)}</select>
          <button onClick={add}><Icon name="plus" size={16} />Add key here</button>
        </>}
      </footer>
    </section>
  )
}
