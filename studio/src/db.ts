/** Projects live in this browser's IndexedDB. If that is blocked, they last until the page closes. On a PC they are files. */
import * as files from './pc'
import type { Project } from './types'
export interface Saved { id: string; name: string; updated: number; thumb?: string; project?: Project; file?: string; outside?: boolean }
const pc = files.pc
const memory = new Map<string, Saved>()
let failed = false
let open: Promise<IDBDatabase> | undefined
function db(): Promise<IDBDatabase> {
  return (open ??= new Promise((ok, no) => {
    const r = indexedDB.open('zino-studio', 1)
    r.onupgradeneeded = () => r.result.createObjectStore('projects', { keyPath: 'id' })
    r.onsuccess = () => ok(r.result)
    r.onerror = () => no(r.error)
  }))
}
async function run<T>(mode: IDBTransactionMode, f: (s: IDBObjectStore) => IDBRequest<T>, fallback: () => T): Promise<T> {
  if (failed) return fallback()
  try {
    const t = (await db()).transaction('projects', mode)
    const req = f(t.objectStore('projects'))
    return await new Promise<T>((ok, no) => { t.oncomplete = () => ok(req.result); t.onerror = t.onabort = () => no(t.error) })
  } catch { failed = true; return fallback() }
}
export const temporary = () => failed
export const listProjects = (): Promise<Saved[]> => (pc ? files.list() : run<Saved[]>('readonly', (s) => s.getAll(), () => [...memory.values()])).then((l) => l.sort((a, b) => b.updated - a.updated))
/** The whole project: lists on a PC only know where it is. */
export const loadProject = async (p: Saved): Promise<Project> => p.project ?? files.load(p.id)
export const saveProject = (p: Saved & { project: Project }): Promise<unknown> => { if (pc) return files.save(p); memory.set(p.id, p); return run<IDBValidKey>('readwrite', (s) => s.put(p), () => p.id) }
export const deleteProject = (id: string): Promise<unknown> => { if (pc) return files.remove(id); memory.delete(id); return run<undefined>('readwrite', (s) => s.delete(id), () => undefined) }

export function remember(key: string, value: unknown) { if (pc) files.keep(key, value); try { localStorage.setItem('zino.' + key, JSON.stringify(value)) } catch { /* private window */ } }
export function recall<T>(key: string, otherwise: T): T { if (pc && key in pc.settings) return pc.settings[key] as T; try { const s = localStorage.getItem('zino.' + key); return s ? (JSON.parse(s) as T) : otherwise } catch { return otherwise } }
