/** Where the finished game should run, and what that needs to know. */
import { useEffect, useRef, useState } from 'react'
import { appIdProblem, suggestId, versionProblem, type AppOptions } from '../apps'
import { recall, remember } from '../db'
import { cleanView, exportGame, openSignKey, saveSignKey, signKey, type ExportKind } from '../files'
import { edit, toast, useStudio } from '../store'
import { Dialog } from './Dialogs'
import { Icon } from './Icon'

const KINDS: { id: ExportKind; name: string; file: string; icon: string; about: string }[] = [
  { id: 'web', name: 'Website', file: '.zip', icon: 'world', about: 'Unpack it on any web host. People play in the browser on computers, phones and tablets, and can install it from there.' },
  { id: 'windows', name: 'Windows', file: '.exe', icon: 'screen', about: 'One program with everything inside, for 64-bit Windows 10 and 11. Windows warns about programs from makers it doesn’t know yet: choose “More info”, then “Run anyway”.' },
  { id: 'android', name: 'Android', file: '.apk', icon: 'tablet', about: 'Open it on a phone or tablet with Android 8 or newer to install it. Android asks once whether you allow apps from this source.' },
  { id: 'ios', name: 'iPhone, iPad', file: '.ipa', icon: 'tablet', about: 'Apple only runs apps that their maker has signed. Tools such as Sideloadly or AltStore sign this file with your Apple account and put it on your iPhone or iPad.' },
  { id: 'stores', name: 'App stores', file: '.zip', icon: 'export', about: 'Projects for Android Studio and Xcode, for Google Play and the App Store. The README inside explains each step.' },
]
export function ExportDialog({ onClose }: { onClose: () => void }) {
  const p = useStudio((s) => s.project), old = p.settings.app, [id, setId] = useState(old?.id ?? suggestId(p.name)), [version, setVersion] = useState(old?.version ?? '1.0'), [orientation, setSide] = useState<AppOptions['orientation']>(old?.orientation ?? 'landscape')
  const [kind, setKind] = useState<ExportKind>(recall('export', 'web')), [online, setOnline] = useState(p.settings.online ?? ''), [, again] = useState(0)
  const [icon, setIcon] = useState(old?.icon), [busy, setBusy] = useState(false), [shown, setShown] = useState(''), file = useRef<HTMLInputElement>(null), keyFile = useRef<HTMLInputElement>(null)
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
  const now = KINDS.find((k) => k.id === kind)!, app = kind === 'android' || kind === 'ios' || kind === 'stores'
  const badId = app ? appIdProblem(id) : '', badVersion = kind === 'web' ? '' : versionProblem(version), badOnline = !online || /^https:\/\/[^\s/]+\.[^\s]+$/.test(online) || /^http:\/\/(localhost|127\.0\.0\.1)[:/]/.test(online) ? '' : 'Must start with https://'
  const bad = !!(badId || badVersion || badOnline)
  const save = async () => {
    setBusy(true)
    const build = (old?.build ?? 0) + (app ? 1 : 0)
    edit('', (q) => ({ ...q, settings: { ...q.settings, app: { id, version, build, orientation, ...(icon && { icon }) }, ...(online ? { online } : { online: undefined }) } }))
    remember('export', kind)
    try { await exportGame(kind, { name: p.name, id, version, build: Math.max(1, build), orientation }); onClose() } catch (e) { toast((e as Error).message) }
    setBusy(false)
  }
  return (
    <Dialog label="Export game" onClose={onClose}>
      <form className="appform" onSubmit={(e) => { e.preventDefault(); if (!bad) void save() }}>
        <h2>Export game</h2>
        <div className="kinds" role="radiogroup" aria-label="Where it should run">
          {KINDS.map((k) => <label key={k.id} className={k.id === kind ? 'on' : ''}><input type="radio" name="kind" value={k.id} checked={k.id === kind} onChange={() => setKind(k.id)} /><Icon name={k.icon} size={20} /><b>{k.name}</b><small>{k.file}</small></label>)}
        </div>
        <p>{now.about}</p>
        <div className="icon">
          <img src={icon ?? shown} alt="Icon of the game" width="72" height="72" />
          <button type="button" onClick={() => file.current!.click()}>Choose icon…</button>
          {icon && <button type="button" onClick={() => setIcon(undefined)}>Use the 3D view</button>}
          <input ref={file} type="file" accept="image/*" hidden onChange={(e) => void pick(e.target.files?.[0])} />
        </div>
        {app && <>
          <label htmlFor="app-id">App ID<small>{badId || 'Must be your own, and never changes later'}</small></label>
          <input id="app-id" value={id} aria-invalid={!!badId} autoCapitalize="off" spellCheck={false} onChange={(e) => setId(e.target.value.trim())} />
        </>}
        {kind !== 'web' && <>
          <label htmlFor="app-version">Version{badVersion && <small>{badVersion}</small>}</label>
          <input id="app-version" value={version} aria-invalid={!!badVersion} inputMode="decimal" onChange={(e) => setVersion(e.target.value.trim())} />
        </>}
        {kind !== 'windows' && <>
          <label htmlFor="app-side">Screen</label>
          <select id="app-side" value={orientation} onChange={(e) => setSide(e.target.value as AppOptions['orientation'])}><option value="landscape">Wide only</option><option value="portrait">Upright only</option><option value="any">Turns any way</option></select>
        </>}
        {p.settings.challenge && <>
          <label htmlFor="app-online">Challenge server<small>{badOnline || (kind === 'windows' ? 'Without one, the challenge is off in the .exe' : 'Without one, ranks stay on each player’s device')}</small></label>
          <input id="app-online" type="url" value={online} placeholder="https://…" aria-invalid={!!badOnline} autoCapitalize="off" spellCheck={false} onChange={(e) => setOnline(e.target.value.trim())} />
        </>}
        {kind === 'android' && !badId && <div className="signing">
          <small>{signKey(id) ? 'Updates must carry the same signing key. It is kept in this browser, so save a copy.' : 'Your first export makes a signing key. If you already have one for this app, open it.'}</small>
          {signKey(id) && <button type="button" onClick={() => void saveSignKey(id)}>Save signing key</button>}
          <button type="button" onClick={() => keyFile.current!.click()}>Open signing key…</button>
          <input ref={keyFile} type="file" accept=".json" hidden onChange={(e) => { const f = e.target.files?.[0]; e.target.value = ''; if (f) void openSignKey(id, f).then(() => { again((n) => n + 1); toast('Signing key opened') }, (x) => toast(x.message)) }} />
        </div>}
        <footer><button type="button" onClick={onClose}>Cancel</button><button className="main" disabled={busy || bad}>{busy ? 'Packing…' : `Export ${now.file}`}</button></footer>
      </form>
    </Dialog>
  )
}
