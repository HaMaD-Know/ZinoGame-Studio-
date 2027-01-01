import { useEffect, useRef, useState } from 'react'
import { guessQuality, Host, keyName } from '../host'
import { recall, remember } from '../db'
import { closeProject, connect, edit, host, pause, play, playOutside, redo, removeSelected, saveNow, stop, undo, useStudio, type Panel, type State, type Tool } from '../store'
import { exportProject, importFiles } from '../files'
import { NativeEngine } from '../native'
import { pc, stay } from '../pc'
import { ExportDialog } from './ExportDialog'
import { CodeEditorGate } from './gate'
import { Files, FileEditor, Side } from './CodeView'
import { ask, Questions } from './Dialogs'
import { fileHistory } from './history'
import { Icon } from './Icon'
import { Inspector } from './Inspector'
import { Add, clipboardKeys, Console, Objects } from './Panels'
import { closePhoto, openPhoto, Photo } from './Photo'
import { AddToScreen, ScreenInspector, Screens, Stage } from './ScreenEditor'
import { Start } from './Start'
import { Timeline } from './Timeline'
import { close as closeTimeline, useTimeline } from '../timeline'

const TOOLS: [Tool, string, string][] = [['select', 'Select', 'Q'], ['move', 'Move', 'W'], ['rotate', 'Rotate', 'E'], ['scale', 'Size', 'R']]
const typing = () => { const e = document.activeElement; return !!e && (e.matches('input:not([type=range]):not([type=checkbox]), textarea, select, [contenteditable=true], .cm-content') || !!e.closest('.blocks, dialog')) }

/** Games with their own pause screen get the Escape key; Stop is still at the top. */
const usesEscape = (p: State['project']) => !!p.screens?.some((s) => s.key === 'escape')

export function App() {
  const { projectId, view, playing, panel, ready, toast, photo } = useStudio()
  const canvas = useRef<HTMLCanvasElement>(null), box = useRef<HTMLDivElement>(null)
  const [left, setLeft] = useState<'objects' | 'add'>('objects')
  useEffect(() => {
    let gone = false
    const quality = recall('quality', -1) >= 0 ? recall('quality', 1) : guessQuality(pc?.engine ? pc.renderer : '')
    useStudio.setState({ quality })
    Host.create(canvas.current!, quality, pc?.engine ? new NativeEngine() : undefined).then((h) => {
      h.covered = 56  // pause, full screen and photo lie there while playing
      if (gone) return
      ;(window as unknown as { zino: unknown }).zino = { host: h, store: useStudio, edit }
      h.keyboard = (e) => useStudio.getState().playing ? !typing() : !typing() && !e.metaKey && !e.ctrlKey && !e.altKey && useStudio.getState().view === 'world' && (useStudio.getState().selected.length === 0 || !['q', 'e', 'r', 'f', 'w', 's', 'a', 'd'].includes(keyName(e)) || flying.current)
      connect(h)
      useStudio.setState({ ready: true })
    }).catch((e: Error) => useStudio.setState({ failure: e.message }))
    return () => { gone = true }
  }, [])
  const flying = useRef(false)
  useEffect(() => {
    if (!pc) return
    stay(() => saveNow(true))
    if (pc.problem) useStudio.setState({ toast: { text: pc.problem + '. The simpler browser engine is used instead.', n: -2 } })
    const full = (e: KeyboardEvent) => { if (e.key === 'F11') { e.preventDefault(); void (document.fullscreenElement ? document.exitFullscreen() : document.documentElement.requestFullscreen()).catch(() => {}) } }
    addEventListener('keydown', full)
    return () => removeEventListener('keydown', full)
  }, [])
  const name = useStudio((s) => (s.projectId ? s.project.name : ''))
  useEffect(() => { if (pc) document.title = name ? name + ' - Zino Studio' : 'Zino Studio' }, [name])
  useEffect(() => { if (host) host.running = projectId !== '' }, [projectId, ready])
  useEffect(() => {
    const c = canvas.current!, on = (e: PointerEvent) => { flying.current = e.type === 'pointerdown' && e.button === 2 }
    c.addEventListener('pointerdown', on)
    c.addEventListener('pointerup', on)
    const key = (e: KeyboardEvent) => {
      const s = useStudio.getState()
      if (!s.projectId || document.querySelector('dialog[open]')) return
      const k = keyName(e), cmd = e.ctrlKey || e.metaKey
      if (cmd && k === 's') { e.preventDefault(); void saveNow(true).then(() => useStudio.setState({ toast: { text: 'Saved', n: -1 } })); setTimeout(() => useStudio.setState((t) => (t.toast?.n === -1 ? { toast: null } : t)), 1500); return }
      if (cmd && k === 'enter') { e.preventDefault(); s.playing ? stop() : play(); return }
      if (s.photo) { if (k === 'escape') closePhoto(); return }
      if (s.playing) { if (k === 'escape' && !document.pointerLockElement && !usesEscape(s.project)) stop(); return }
      if (typing() || s.view !== 'world') return
      if (cmd) {
        if (k === 'z') { e.preventDefault(); e.shiftKey ? redo() : undo() } else if (k === 'y') { e.preventDefault(); redo() }
        else if (k === 'a') { e.preventDefault(); useStudio.setState({ selected: s.project.scenes.find((c) => c.id === s.sceneId)!.objects.map((o) => o.id) }) }
        else if (k in clipboardKeys && !e.shiftKey) { e.preventDefault(); clipboardKeys[k as 'c']() }
        return
      }
      if (k === 'delete' || e.key === 'Delete' || e.key === 'Backspace') { e.preventDefault(); removeSelected() }
      else if (k === 'escape') { if (useTimeline.getState().open) closeTimeline(); else useStudio.setState({ selected: [] }) }
      else if (!flying.current && s.selected.length) { const t = TOOLS.find((t) => t[2].toLowerCase() === k); if (t) useStudio.setState({ tool: t[0] }); else if (k === 'f') host?.command('focus', { ids: s.selected }) }
    }
    addEventListener('keydown', key)
    const save = () => { if (document.hidden) void saveNow() }
    document.addEventListener('visibilitychange', save)
    return () => { removeEventListener('keydown', key); document.removeEventListener('visibilitychange', save); c.removeEventListener('pointerdown', on); c.removeEventListener('pointerup', on) }
  }, [])
  const errors = useStudio((s) => s.logs.filter((l) => l.kind === 'error').length)
  return (
    <div className={`app ${view === 'ui' && playing ? 'world' : view} ${playing ? 'playing' : ''} ${projectId ? '' : 'home'}`} data-panel={panel ?? ''} onDragOver={(e) => { if (e.dataTransfer.types.includes('Files')) e.preventDefault() }} onDrop={(e) => { if (e.dataTransfer.files.length && projectId) { e.preventDefault(); void importFiles([...e.dataTransfer.files]) } }}>
      {projectId && <Top />}
      {projectId && view === 'world' && (
        <aside className="left">
          <div className="seg tabs" role="group" aria-label="Left panel"><button aria-pressed={left === 'objects'} onClick={() => setLeft('objects')}>Objects</button><button aria-pressed={left === 'add'} onClick={() => setLeft('add')}>Add</button></div>
          {(panel === 'add' ? 'add' : panel === 'objects' ? 'objects' : left) === 'add' ? <Add /> : <Objects />}
        </aside>
      )}
      {projectId && view === 'ui' && (
        <aside className="left">
          <div className="seg tabs" role="group" aria-label="Left panel"><button aria-pressed={left === 'objects'} onClick={() => setLeft('objects')}>Screens</button><button aria-pressed={left === 'add'} onClick={() => setLeft('add')}>Add</button></div>
          {(panel === 'add' ? 'add' : panel === 'objects' ? 'objects' : left) === 'add' ? <AddToScreen /> : <Screens />}
        </aside>
      )}
      {projectId && view === 'code' && <><aside className="left"><Files /></aside><main className="editor"><CodeEditorGate><FileEditor /></CodeEditorGate></main></>}
      <div className="viewport" ref={box}>
        <canvas ref={canvas} id="zino-view" aria-label="Scene" />
        {projectId && ready && !playing && view === 'world' && !photo && <Tools />}
        {projectId && ready && !playing && view === 'ui' && <Stage />}
        {projectId && ready && photo && <Photo />}
        {playing && !photo && <div className="playbar"><button onClick={stop}><Icon name="stop" size={18} />Stop</button><button aria-label="Pause" title="Pause" onClick={pause}><PauseIcon /></button><button aria-label="Full screen" title="Full screen" onClick={() => void (document.fullscreenElement ? document.exitFullscreen() : box.current!.requestFullscreen?.())?.catch(() => {})}><Icon name="full" size={18} /></button><button aria-label="Photo" title="Take a photo" onClick={openPhoto}><Icon name="photo" size={18} /></button></div>}
      </div>
      {projectId && <aside className="right">{view === 'world' ? <Inspector /> : view === 'ui' ? <ScreenInspector /> : <Side />}</aside>}
      {projectId && <Bottom errors={errors} />}
      {projectId && <PhoneBar errors={errors} />}
      {!projectId && <Start />}
      {toast && <div className="toast" role="status">{toast.text}</div>}
      <Questions />
    </div>
  )
}
const PANELS: [Exclude<Panel, null> | 'ui', string, string][] = [['objects', 'list', 'Objects'], ['add', 'plus', 'Add'], ['inspect', 'tune', 'Change'], ['ui', 'screen', 'UI'], ['code', 'blocks', 'Code'], ['console', 'console', 'Console']]
function PhoneBar({ errors }: { errors: number }) {
  const view = useStudio((s) => s.view), panel = useStudio((s) => s.panel)
  const open = (p: (typeof PANELS)[number][0]) => useStudio.setState((s: State) => p === 'ui' ? { view: s.view === 'ui' ? 'world' : 'ui', panel: null } : { panel: s.panel === p ? null : p, view: s.view === 'ui' && p !== 'code' ? 'ui' : p === 'code' && s.panel !== p ? 'code' : 'world' })
  return <nav className="phone">{PANELS.map(([p, i, l]) => <button key={l} aria-pressed={p === 'ui' ? view === 'ui' : panel === p} onClick={() => open(p)}><Icon name={i} /><span>{p === 'objects' && view === 'ui' ? 'Screens' : l}</span>{p === 'console' && errors > 0 && <i />}</button>)}</nav>
}
function PauseIcon() { const on = useStudio((s) => s.paused); return <Icon name={on ? 'play' : 'pause'} size={18} /> }

function Top() {
  const { project, view, playing, past, future, saved, ready } = useStudio()
  const [menu, setMenu] = useState(false), [app, setApp] = useState(false), inFile = view === 'code'
  useEffect(() => { if (!menu) return; const off = (e: Event) => { if (!(e.target as Element).closest?.('.menu')) setMenu(false) }; addEventListener('pointerdown', off); return () => removeEventListener('pointerdown', off) }, [menu])
  const item = (icon: string, text: string, f: () => void) => <button role="menuitem" onClick={() => { setMenu(false); f() }}><Icon name={icon} size={18} />{text}</button>
  return (
    <header className="top">
      <div className="menu">
        <button aria-haspopup="menu" aria-expanded={menu} onClick={() => setMenu(!menu)}><img src="icon.svg" alt="" width="24" height="24" /><b>{project.name}</b><Icon name="down" size={14} /></button>
        {menu && <div role="menu">
          {item('home', 'All games', closeProject)}
          {item('text', 'Rename…', async () => { const n = await ask('Name of your game', project.name, 'Rename'); if (n) edit('', (p) => ({ ...p, name: n })) })}
          {item('export', 'Save as .zino file', () => void exportProject())}
          {item('tablet', 'Export game…', () => setApp(true))}
          <Quality />
        </div>}
      </div>
      {app && <ExportDialog onClose={() => setApp(false)} />}
      <span className="note saved">{saved === 'saved' ? 'Saved' : saved === 'saving' ? 'Saving…' : saved === 'failed' ? 'Not saved' : 'Not kept after closing: storage is off'}</span>
      <span className="gap" />
      <button className={'main playbtn'} disabled={!ready} onClick={playing ? stop : play} title="Ctrl+Enter"><Icon name={playing ? 'stop' : 'play'} size={18} />{playing ? 'Stop' : 'Play'}</button>
      {pc && <button aria-label="Play in its own window" title="Play in its own window" onClick={() => void playOutside()}><Icon name="window" size={18} /></button>}
      <span className="gap" />
      <button aria-label="Undo" title="Undo" disabled={playing || (!inFile && !past.length)} onClick={() => (inFile && fileHistory.undo ? fileHistory.undo() : undo())}><Icon name="undo" /></button>
      <button aria-label="Redo" title="Redo" disabled={playing || (!inFile && !future.length)} onClick={() => (inFile && fileHistory.redo ? fileHistory.redo() : redo())}><Icon name="redo" /></button>
      <div className="seg views" role="group" aria-label="View"><button aria-pressed={view === 'world'} onClick={() => useStudio.setState({ view: 'world' })}><Icon name="world" size={18} />World</button><button aria-pressed={view === 'ui'} onClick={() => useStudio.setState({ view: 'ui' })}><Icon name="screen" size={18} />UI</button><button aria-pressed={view === 'code'} onClick={() => useStudio.setState({ view: 'code' })}><Icon name="blocks" size={18} />Code</button></div>
    </header>
  )
}
function Quality() {
  const q = useStudio((s) => s.quality)
  return <label className="pick">Graphics<select id="quality" value={q} onChange={(e) => useStudio.setState({ quality: +e.target.value })}>{['Low', 'Medium', 'High', 'Ultra'].map((l, i) => <option key={l} value={i}>{l}</option>)}</select></label>
}
function Tools() {
  const tool = useStudio((s) => s.tool), snap = useStudio((s) => s.snap), grid = useStudio((s) => s.grid)
  return (
    <div className="tools" role="toolbar" aria-label="Tools">
      {TOOLS.map(([t, l, k]) => <button key={t} aria-pressed={tool === t} aria-label={l} title={`${l} (${k})`} onClick={() => useStudio.setState({ tool: t })}><Icon name={t} /></button>)}
      <hr />
      <button aria-pressed={snap} aria-label="Snap to steps" title="Snap to steps" onClick={() => useStudio.setState({ snap: !snap })}><Icon name="magnet" /></button>
      <button aria-pressed={grid} aria-label="Grid" title="Grid" onClick={() => useStudio.setState({ grid: !grid })}><Icon name="grid" /></button>
      <button aria-label="Look from above" title="Look from above" onClick={() => host?.command('view', { side: 'top' })}><Icon name="top" /></button>
      <button aria-label="Normal view" title="Normal view" onClick={() => host?.command('view', { side: 'home' })}><Icon name="home" /></button>
      <button aria-label="Photo mode" title="Photo mode" onClick={openPhoto}><Icon name="photo" /></button>
    </div>
  )
}
function Bottom({ errors }: { errors: number }) {
  const [open, setOpen] = useState(recall('console', false)), playing = useStudio((s) => s.playing), animating = useTimeline((s) => !!s.open) && !playing, last = useStudio((s) => s.logs.at(-1)), [stats, setStats] = useState('')
  useEffect(() => { const t = setInterval(() => { const s = host?.command<{ fps: number; draws: number; triangles: number }>('state'); if (s) setStats(`${Math.round(s.fps)} fps, ${(s.triangles / 1000).toFixed(0)}k triangles`) }, 1000); return () => clearInterval(t) }, [])
  return (
    <footer className={'bottom ' + (animating ? 'animating' : open ? 'open' : '')}>
      {animating && <Timeline />}
      <button className="bar" aria-expanded={open} onClick={() => { setOpen(!open); remember('console', !open) }}><Icon name="console" size={17} /><b>Console</b>{errors > 0 && <em>{errors} {errors === 1 ? 'mistake' : 'mistakes'}</em>}{!open && last && <span className={last.kind}>{last.text}</span>}<span className="gap" /><small>{stats}</small></button>
      <Console />
    </footer>
  )
}
