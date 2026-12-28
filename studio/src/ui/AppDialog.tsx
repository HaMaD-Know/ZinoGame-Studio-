/** Asks what an app needs to know, then saves the projects for Android Studio and Xcode. */
import { useEffect, useRef, useState } from 'react'
import { appIdProblem, suggestId, versionProblem, type AppOptions } from '../apps'
import { cleanView, exportApp } from '../files'
import { edit, toast, useStudio } from '../store'
import { Dialog } from './Dialogs'

export function AppDialog({ onClose }: { onClose: () => void }) {
  const p = useStudio((s) => s.project), old = p.settings.app, [id, setId] = useState(old?.id ?? suggestId(p.name)), [version, setVersion] = useState(old?.version ?? '1.0'), [orientation, setSide] = useState<AppOptions['orientation']>(old?.orientation ?? 'landscape')
  const [icon, setIcon] = useState(old?.icon), [busy, setBusy] = useState(false), [shown, setShown] = useState(''), file = useRef<HTMLInputElement>(null)
  useEffect(() => { if (!icon) setShown(cleanView().toDataURL('image/jpeg', 0.8)) }, [icon])
  const pick = async (f?: File) => {
    if (!f) return
    try {
      const b = await createImageBitmap(f), c = document.createElement('canvas'), k = 1024 / Math.min(b.width, b.height)
      c.width = c.height = 1024
      c.getContext('2d')!.drawImage(b, (1024 - b.width * k) / 2, (1024 - b.height * k) / 2, b.width * k, b.height * k)
      setIcon(c.toDataURL(f.type === 'image/png' ? 'image/png' : 'image/jpeg', 0.9))
    } catch { toast('This picture could not be read') }
  }
  const badId = appIdProblem(id), badVersion = versionProblem(version)
  const save = async () => {
    setBusy(true)
    const build = (old?.build ?? 0) + 1, app = { id, version, build, orientation, ...(icon && { icon }) }
    edit('', (q) => ({ ...q, settings: { ...q.settings, app } }))
    try { await exportApp({ name: p.name, id, version, build, orientation }); onClose() } catch (e) { toast((e as Error).message) }
    setBusy(false)
  }
  return (
    <Dialog label="Export as app" onClose={onClose}>
      <form className="appform" onSubmit={(e) => { e.preventDefault(); if (!badId && !badVersion) void save() }}>
        <h2>Export as app</h2>
        <p>Makes a project for Android and one for iPhone and iPad, with your game inside. The README in the zip explains how to install the app and how to put it in the stores.</p>
        <div className="icon">
          <img src={icon ?? shown} alt="App icon" width="72" height="72" />
          <button type="button" onClick={() => file.current!.click()}>Choose icon…</button>
          {icon && <button type="button" onClick={() => setIcon(undefined)}>Use the 3D view</button>}
          <input ref={file} type="file" accept="image/*" hidden onChange={(e) => void pick(e.target.files?.[0])} />
        </div>
        <label htmlFor="app-id">App ID<small>{badId || 'Must be your own, and never changes later'}</small></label>
        <input id="app-id" value={id} aria-invalid={!!badId} autoCapitalize="off" spellCheck={false} onChange={(e) => setId(e.target.value.trim())} />
        <label htmlFor="app-version">Version{badVersion && <small>{badVersion}</small>}</label>
        <input id="app-version" value={version} aria-invalid={!!badVersion} inputMode="decimal" onChange={(e) => setVersion(e.target.value.trim())} />
        <label htmlFor="app-side">Screen</label>
        <select id="app-side" value={orientation} onChange={(e) => setSide(e.target.value as AppOptions['orientation'])}><option value="landscape">Wide only</option><option value="portrait">Upright only</option><option value="any">Turns any way</option></select>
        <footer><button type="button" onClick={onClose}>Cancel</button><button className="main" disabled={busy || !!badId || !!badVersion}>{busy ? 'Packing…' : 'Save app projects'}</button></footer>
      </form>
    </Dialog>
  )
}
