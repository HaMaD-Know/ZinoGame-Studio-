import { useEffect, useRef, type ReactNode } from 'react'
import { create } from 'zustand'

interface Q { text: string; detail?: string; value?: string; yes: string; done: (v: string | null) => void }
const useQ = create<{ q: Q | null }>(() => ({ q: null }))
/** Asks for a line of text. Resolves to null when cancelled. */
export const ask = (text: string, value = '', yes = 'OK') => new Promise<string | null>((done) => useQ.setState({ q: { text, value, yes, done } }))
export const confirm = (text: string, yes: string, detail?: string) => new Promise<boolean>((ok) => useQ.setState({ q: { text, detail, yes, done: (v) => ok(v !== null) } }))

export function Dialog({ children, onClose, label }: { children: ReactNode; onClose: () => void; label: string }) {
  const d = useRef<HTMLDialogElement>(null)
  useEffect(() => { const e = d.current!; e.showModal(); return () => e.close() }, [])
  return <dialog ref={d} aria-label={label} onCancel={(e) => { e.preventDefault(); onClose() }} onPointerDown={(e) => { if (e.target === d.current) onClose() }}>{children}</dialog>
}
export function Questions() {
  const q = useQ((s) => s.q), input = useRef<HTMLInputElement>(null)
  useEffect(() => { input.current?.select() }, [q])
  if (!q) return null
  const end = (v: string | null) => { useQ.setState({ q: null }); q.done(v) }
  return (
    <Dialog label={q.text} onClose={() => end(null)}>
      <form className="ask" onSubmit={(e) => { e.preventDefault(); end(q.value === undefined ? '' : input.current!.value.trim() || null) }}>
        <h2>{q.text}</h2>
        {q.detail && <p>{q.detail}</p>}
        {q.value !== undefined && <input ref={input} id="ask-text" defaultValue={q.value} autoComplete="off" />}
        <footer><button type="button" onClick={() => end(null)}>Cancel</button><button className="main">{q.yes}</button></footer>
      </form>
    </Dialog>
  )
}
