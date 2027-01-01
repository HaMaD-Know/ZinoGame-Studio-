/** Zino Studio for PC: the page runs inside a program that holds the native engine and keeps projects as files. */
import type { Saved } from './db'
import type { Project } from './types'

interface PC {
  engine: boolean  // false when the graphics card can't run the native engine; then the browser's one does the work
  problem: string
  renderer: string
  dialogs: boolean  // the program shows the system's own file dialogs
  settings: Record<string, unknown>
  open: string  // the game that the program was started with
  notice: string
  games: string  // the games folder
}
export const pc = (globalThis as { zinoPC?: PC }).zinoPC

/** Asks the program for something. Its refusals arrive as readable errors. */
export async function ask(what: string, args: Record<string, string> = {}, body?: BodyInit): Promise<Response> {
  const r = await fetch(`pc/${what}?${new URLSearchParams(args)}`, { method: 'POST', body }).catch(() => { throw new Error('Zino Studio is not answering. Is it still running?') })
  if (!r.ok) throw new Error((await r.text()) || 'Zino Studio could not do that')
  return r
}
const answer = async (what: string, args?: Record<string, string>, body?: BodyInit) => (await ask(what, args, body)).json()

export const list = (): Promise<Saved[]> => answer('list')
export const load = async (id: string): Promise<Project> => (await ask('load', { id })).json()
let saving: Promise<unknown> = Promise.resolve()
/** One after the other, so that an older version never lands on a newer one. */
export const save = (s: Saved & { project: Project }) => (saving = saving.catch(() => {}).then(() => write(s)))
async function write(s: Saved & { project: Project }) {
  await ask('save', { id: s.id, name: s.name }, JSON.stringify(s.project))
  if (s.thumb?.startsWith('data:')) await ask('picture', { id: s.id }, await (await fetch(s.thumb)).blob())
}
export const remove = (id: string) => ask('delete', { id })
/** The place a file was written to, or '' when the person cancelled. */
export const exported = async (name: string, data: Blob): Promise<string> => (await answer('export', { name }, data)).file
export const choose = async (): Promise<string> => (await answer('open')).id
/** The game in a window of its own, drawn straight to the screen. */
export const run = (p: Project) => ask('run', {}, JSON.stringify(p))
export const showFolder = () => ask('folder')

let changed: Record<string, unknown> = {}, timer = 0
/** Settings are written a moment later, all at once. */
export function keep(key: string, value: unknown) {
  pc!.settings[key] = changed[key] = value
  clearTimeout(timer)
  timer = window.setTimeout(flush, 300)
}
export async function flush() {
  clearTimeout(timer)
  const c = changed
  changed = {}
  if (Object.keys(c).length) await ask('set', {}, JSON.stringify(c)).catch(() => {})
}
/** Tells the program that a page is open, and saves when its window closes. */
export function stay(last: () => Promise<void>) {
  new EventSource('alive')
  Object.assign(globalThis, { zinoLeave: async () => { try { await last(); await flush() } finally { void ask('leave') } } })
}
