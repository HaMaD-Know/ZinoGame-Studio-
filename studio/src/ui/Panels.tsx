import { useMemo, useRef, useState, type ReactNode } from 'react'
import { CATALOG } from '../catalog'
import type { Obj } from '../types'
import { addItem, copySelected, duplicate, edit, editObjects, editScene, host, openFile, openScene, paste, removeSelected, sceneOf, scene, uid, useStudio } from '../store'
import { ask, confirm } from './Dialogs'
import { Icon, kindIcon } from './Icon'
import { importFiles } from '../files'

/** The scene as a tree. Drag an object onto another to make it move along with it. */
export function Objects() {
  const objects = useStudio((s) => sceneOf(s).objects), selected = useStudio((s) => s.selected)
  const [q, setQ] = useState(''), [closed, setClosed] = useState<Set<number>>(new Set()), [over, setOver] = useState<number | null>(null)
  const drag = useRef(0)
  const kids = useMemo(() => { const ids = new Set(objects.map((o) => o.id)), m = new Map<number, Obj[]>(); for (const o of objects) { const p = o.parent && ids.has(o.parent) ? o.parent : 0; m.set(p, [...(m.get(p) ?? []), o]) } return m }, [objects])
  const inside = (id: number, of: number): boolean => { for (let o = objects.find((k) => k.id === id); o; o = objects.find((k) => k.id === o!.parent)) if (o.id === of) return true; return false }
  const adopt = (id: number, parent: number) => {
    if (!id || id === parent || inside(parent, id)) return
    const o = objects.find((k) => k.id === id)!, at = (k?: Obj): [number, number, number] => { let p: [number, number, number] = [0, 0, 0]; for (; k; k = objects.find((j) => j.id === k!.parent)) p = [p[0] + k.pos[0], p[1] + k.pos[1], p[2] + k.pos[2]]; return p }
    const a = at(o), b = at(objects.find((k) => k.id === parent))
    editObjects('', (k) => (k.id === id ? { ...k, parent: parent || undefined, pos: [a[0] - b[0], a[1] - b[1], a[2] - b[2]] } : k))
  }
  const pick = (e: { shiftKey: boolean; metaKey: boolean; ctrlKey: boolean }, id: number) => useStudio.setState({ selected: e.shiftKey || e.metaKey || e.ctrlKey ? (selected.includes(id) ? selected.filter((i) => i !== id) : [...selected, id]) : [id] })
  const rename = async (o: Obj) => { const n = await ask('Name of this object', o.name, 'Rename'); if (n) editObjects('', (k) => (k.id === o.id ? { ...k, name: n } : k)) }
  const row = (o: Obj, depth: number): ReactNode[] => {
    const sub = kids.get(o.id)
    return [
      <li key={o.id} className={(selected.includes(o.id) ? 'on ' : '') + (over === o.id ? 'over ' : '') + (o.visible === false ? 'dim' : '')} style={{ paddingLeft: 6 + depth * 16 }} draggable
        onDragStart={(e) => { drag.current = o.id; e.dataTransfer.effectAllowed = 'move' }} onDragOver={(e) => { e.preventDefault(); setOver(o.id) }} onDragLeave={() => setOver(null)} onDrop={(e) => { e.stopPropagation(); setOver(null); adopt(drag.current, o.id) }}>
        {sub ? <button className="fold" aria-label={closed.has(o.id) ? 'Open' : 'Close'} onClick={() => setClosed((c) => { const n = new Set(c); if (!n.delete(o.id)) n.add(o.id); return n })}><Icon name={closed.has(o.id) ? 'right' : 'down'} size={14} /></button> : <span className="fold" />}
        <button className="name" onClick={(e) => pick(e, o.id)} onDoubleClick={() => void rename(o)} aria-pressed={selected.includes(o.id)}><Icon name={kindIcon(o)} size={17} /><span>{o.name}</span>{!!o.scripts?.length && <Icon name="blocks" size={13} />}</button>
        <button className="eye" aria-label={o.visible === false ? `Show ${o.name}` : `Hide ${o.name}`} onClick={() => editObjects('', (k) => (k.id === o.id ? { ...k, visible: k.visible === false ? undefined : false } : k))}><Icon name={o.visible === false ? 'hidden' : 'eye'} size={16} /></button>
      </li>,
      ...(sub && !closed.has(o.id) ? sub.flatMap((k) => row(k, depth + 1)) : []),
    ]
  }
  const shown = q ? objects.filter((o) => (o.name + ' ' + (o.tag ?? '')).toLowerCase().includes(q.toLowerCase())).flatMap((o) => row(o, 0)) : (kids.get(0) ?? []).flatMap((o) => row(o, 0))
  return (
    <section className="objects" onDragOver={(e) => e.preventDefault()} onDrop={() => adopt(drag.current, 0)}>
      <Scenes />
      <label className="find"><Icon name="search" size={16} /><input id="find-object" placeholder="Find an object" value={q} onChange={(e) => setQ(e.target.value)} /></label>
      <ul>{shown}</ul>
      {!objects.length && <p className="hint">This scene is empty. Open Add and start with some ground and a player.</p>}
      {selected.length > 0 && (
        <footer className="row">
          <button title="Zoom to it (F)" aria-label="Zoom to it" onClick={() => host?.command('focus', { ids: selected })}><Icon name="focus" /></button>
          <button title="Make a second one (Ctrl+D)" aria-label="Duplicate" onClick={duplicate}><Icon name="copy" /></button>
          <button title="Put into a group" aria-label="Group" onClick={group}><Icon name="zone" /></button>
          <button title="Delete" aria-label="Delete" onClick={removeSelected}><Icon name="trash" /></button>
        </footer>
      )}
    </section>
  )
}
export function group() {
  const ids = new Set(useStudio.getState().selected), all = scene().objects, tops = all.filter((o) => ids.has(o.id) && !o.parent)
  if (!tops.length) return
  const c = [0, 1, 2].map((i) => +(tops.reduce((a, o) => a + o.pos[i], 0) / tops.length).toFixed(3)) as [number, number, number], id = all.reduce((m, o) => Math.max(m, o.id), 0) + 1
  editScene('', (s) => ({ ...s, objects: [...s.objects.map((o) => (tops.includes(o) ? { ...o, parent: id, pos: [o.pos[0] - c[0], o.pos[1] - c[1], o.pos[2] - c[2]] as [number, number, number] } : o)), { id, name: 'Group', pos: c }] }), { selected: [id] })
}
function Scenes() {
  const scenes = useStudio((s) => s.project.scenes), id = useStudio((s) => s.sceneId), start = useStudio((s) => s.project.startScene)
  const now = scenes.find((s) => s.id === id)!
  const add = async () => { const n = await ask('Name of the new scene', `Scene ${scenes.length + 1}`, 'Create'); if (!n) return; const k = uid(); edit('', (p) => ({ ...p, scenes: [...p.scenes, { id: k, name: n, env: { ...now.env }, objects: [] }] }), { sceneId: k, selected: [] }) }
  return (
    <div className="row scenes">
      <select id="scene" aria-label="Scene" value={id} onChange={(e) => (e.target.value === '+' ? void add() : openScene(e.target.value))}>{scenes.map((s) => <option key={s.id} value={s.id}>{s.name}{s.id === start && scenes.length > 1 ? ' (first)' : ''}</option>)}<option value="+">New scene…</option></select>
      <button aria-label="Rename scene" title="Rename scene" onClick={async () => { const n = await ask('Name of this scene', now.name, 'Rename'); if (n) editScene('', (s) => ({ ...s, name: n })) }}><Icon name="text" size={16} /></button>
      {scenes.length > 1 && <button aria-label="Delete scene" title="Delete scene" onClick={async () => { if (await confirm(`Delete the scene ${now.name}?`, 'Delete', 'You can still undo this.')) { const other = scenes.find((s) => s.id !== id)!; edit('', (p) => ({ ...p, startScene: p.startScene === id ? other.id : p.startScene, scenes: p.scenes.filter((s) => s.id !== id) }), { sceneId: other.id, selected: [] }) } }}><Icon name="trash" size={16} /></button>}
    </div>
  )
}

export function Add() {
  const [q, setQ] = useState(''), assets = useStudio((s) => s.project.assets), file = useRef<HTMLInputElement>(null)
  const groups = CATALOG.map((g) => ({ ...g, items: g.items.filter((i) => !q || `${g.name} ${i.name} ${i.tip ?? ''}`.toLowerCase().includes(q.toLowerCase())) })).filter((g) => g.items.length)
  const models = assets.filter((a) => a.type === 'model' && a.name.toLowerCase().includes(q.toLowerCase()))
  return (
    <section className="add">
      <label className="find"><Icon name="search" size={16} /><input id="find-item" placeholder="Search things to add" value={q} onChange={(e) => setQ(e.target.value)} /></label>
      <div className="scroll">
        {groups.map((g) => (
          <div key={g.name}><h3>{g.name}</h3><div className="tiles">{g.items.map((i) => <button key={i.name} title={i.tip} onClick={() => { addItem(i); if (innerWidth < 860) useStudio.setState({ panel: null }) }}><Icon name={i.icon} size={26} /><span>{i.name}</span></button>)}</div></div>
        ))}
        <h3>Your files</h3>
        <div className="tiles">
          {models.map((a) => <button key={a.id} onClick={() => addItem({ name: a.name, icon: 'cube', make: () => ({ shape: 'model:' + a.id, body: { type: 'static' }, ...(a.anims?.length && { anim: a.anims[0] }) }) })}><Icon name="cube" size={26} /><span>{a.name}</span></button>)}
          <button onClick={() => file.current!.click()}><Icon name="import" size={26} /><span>Import…</span></button>
        </div>
        <p className="hint">Import 3D models (.glb), pictures and sounds. Pictures appear under Look, sounds in every sound list.</p>
        <input ref={file} id="import-files" type="file" multiple hidden accept=".glb,.png,.jpg,.jpeg,.webp,.mp3,.wav,.ogg,.m4a,.zino,.json" onChange={(e) => { void importFiles([...e.target.files!]); e.target.value = '' }} />
      </div>
    </section>
  )
}

export function Console() {
  const logs = useStudio((s) => s.logs), scripts = useStudio((s) => s.project.scripts)
  return (
    <section className="console">
      <ol>{logs.length ? [...logs].reverse().map((l) => (
        <li key={l.n} className={l.kind}>{l.script && l.line ? <button onClick={() => openFile(l.script!, l.line)}>{scripts.find((s) => s.id === l.script)?.name ?? 'Script'}:{l.line}</button> : null}<span>{l.text}</span></li>
      )) : <li className="hint">What your scripts print shows up here, and so do mistakes.</li>}</ol>
    </section>
  )
}
export const clipboardKeys = { c: copySelected, v: () => paste(), d: duplicate, g: group }
