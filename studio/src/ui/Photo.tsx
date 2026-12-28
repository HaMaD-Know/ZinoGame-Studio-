/** Photo mode: the picture stands still while the engine follows light around the scene, and gets cleaner the longer it runs. */
import { useEffect, useState } from 'react'
import { recall, remember } from '../db'
import { host, toast, useStudio } from '../store'
import { savePicture } from '../files'
import { Icon } from './Icon'

const STEPS: [number, string][] = [[64, 'Quick'], [300, 'Good'], [1500, 'Best']]
export const openPhoto = () => useStudio.setState({ photo: true, selected: [] })
export const closePhoto = () => useStudio.setState({ photo: false })

export function Photo() {
  const [samples, setSamples] = useState<number>(recall('photo', 300)), [done, setDone] = useState(0), [busy, setBusy] = useState(false)
  useEffect(() => { host?.command('photo', { on: true, samples }) }, [samples])
  useEffect(() => {
    const t = setInterval(() => { const s = host?.command<{ photo: number; photoOf: number }>('state'); if (!s) return; if (!s.photoOf) closePhoto(); else setDone(Math.min(1, s.photo / s.photoOf)) }, 200)
    return () => { clearInterval(t); host?.command('photo', { on: false }) }
  }, [])
  const save = async () => {
    setBusy(true)
    try { await savePicture() } catch { toast('The picture could not be saved') }
    setBusy(false)
  }
  return (
    <div className="photo" role="region" aria-label="Photo mode">
      <div className="progress" role="progressbar" aria-label="Picture quality" aria-valuemin={0} aria-valuemax={100} aria-valuenow={Math.round(done * 100)}><i style={{ width: `${done * 100}%` }} /></div>
      <span>{done >= 1 ? 'Finished' : `Tracing light, ${Math.floor(done * 100)}%`}</span>
      <div className="seg" role="group" aria-label="Quality">{STEPS.map(([n, l]) => <button key={n} aria-pressed={samples === n} onClick={() => { setSamples(n); remember('photo', n) }}>{l}</button>)}</div>
      <button className="main" disabled={busy || done === 0} onClick={() => void save()}><Icon name="export" size={18} />Save picture</button>
      <button onClick={closePhoto}>Close</button>
    </div>
  )
}
