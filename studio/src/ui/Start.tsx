import { useEffect, useRef, useState } from 'react'
import { deleteProject, listProjects, loadProject, saveProject, type Saved } from '../db'
import { choose, load, pc, showFolder } from '../pc'
import { emptyProject, openProject, toast, uid, useStudio } from '../store'
import { SAMPLES, sample } from '../samples'
import { checkProject, importFiles } from '../files'
import { ask, confirm } from './Dialogs'
import { Icon } from './Icon'

export function Start() {
  const [mine, setMine] = useState<Saved[]>([]), ready = useStudio((s) => s.ready), failure = useStudio((s) => s.failure), file = useRef<HTMLInputElement>(null)
  const refresh = () => void listProjects().then(setMine)
  useEffect(() => { refresh(); const t = setTimeout(refresh, 900); return () => clearTimeout(t) }, [])
  const tries = async (f: () => Promise<unknown>) => { try { await f() } catch (e) { toast((e as Error).message); refresh() } }
  const open = (p: Saved) => tries(async () => openProject(checkProject(await loadProject(p)), p.id, p.thumb, !!pc))
  /** A file anywhere on this computer. Changes go back into it. */
  const byId = async (id: string) => { const all = await listProjects(); openProject(checkProject(await load(id)), id, all.find((p) => p.id === id)?.thumb, true) }
  useEffect(() => {
    if (!ready || !pc) return
    if (pc.notice) toast(pc.notice)
    if (pc.open) { const id = pc.open; pc.open = ''; void tries(() => byId(id)) }
  }, [ready])
  const create = async (blank: boolean) => { const n = await ask('Name of your game', 'My game', 'Create'); if (n) try { openProject({ ...(blank ? emptyProject() : await sample('starter')), name: n }) } catch (e) { toast((e as Error).message) } }
  return (
    <main className="start">
      <header><img src="icon.svg" alt="" width="44" height="44" /><h1>Zino Studio</h1><p>{failure ? 'The engine could not start.' : ready ? 'Build a 3D game with blocks or C++.' : 'Starting the engine…'}</p></header>
      {failure && <p className="mistake">{failure}</p>}
      <div className="row wrap">
        <button className="main" disabled={!ready} onClick={() => void create(false)}><Icon name="plus" />New game</button>
        <button disabled={!ready} onClick={() => void create(true)}>Empty project</button>
        <button disabled={!ready} onClick={() => (pc?.dialogs ? void tries(async () => { const id = await choose(); if (id) await byId(id) }) : file.current!.click())}><Icon name="import" />Open a .zino file</button>
        {pc?.dialogs && <button onClick={() => void tries(showFolder)} title={pc.games}><Icon name="folder" />Games folder</button>}
        <input ref={file} id="open-file" type="file" hidden accept=".zino,application/json" onChange={(e) => { void importFiles([...e.target.files!].map((f) => new File([f], f.name.replace(/\.json$/, '.zino')))); e.target.value = '' }} />
      </div>
      {mine.length > 0 && <>
        <h2>Your games</h2>
        <div className="cards">{mine.map((p) => (
          <article key={p.id}>
            <button disabled={!ready} title={p.file} onClick={() => void open(p)}>{p.thumb ? <img src={p.thumb} alt="" /> : <span className="blank"><Icon name="world" size={40} /></span>}<b>{p.name}</b><small>{new Date(p.updated).toLocaleDateString(undefined, { day: 'numeric', month: 'long', hour: '2-digit', minute: '2-digit' })}</small></button>
            <div className="row"><button aria-label={`Copy ${p.name}`} title="Make a copy" onClick={() => void tries(async () => { await saveProject({ ...p, id: uid(), name: p.name + ' copy', project: { ...(await loadProject(p)), name: p.name + ' copy' }, updated: Date.now() }); refresh() })}><Icon name="copy" size={17} /></button><button aria-label={`Delete ${p.name}`} title="Delete" onClick={async () => { if (p.outside ? await confirm(`Take ${p.name} off this list?`, 'Take off', `The file stays where it is: ${p.file}`) : await confirm(`Delete ${p.name}?`, 'Delete', pc?.dialogs ? 'The file moves to the Recycle Bin.' : 'This cannot be undone.')) await tries(async () => { await deleteProject(p.id); refresh() }) }}><Icon name="trash" size={17} /></button></div>
          </article>
        ))}</div>
      </>}
      <h2>Finished games to play and take apart</h2>
      <div className="cards">{SAMPLES.map((s) => <article key={s.id}><button disabled={!ready} onClick={() => sample(s.id).then((p) => openProject(p, uid(), `games/${s.id}.jpg`), (e: Error) => toast(e.message))}><img src={`games/${s.id}.jpg`} alt="" /><b>{s.name}</b><small>{s.about}</small></button></article>)}</div>
    </main>
  )
}
