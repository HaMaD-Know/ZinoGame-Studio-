/** Connects a playing game to its online service: the game's own server, Claude's shared storage, or only this device. */
import { Challenge, type ChallengeCfg, type Store } from './challenge'
import type { EngineEvent, Host } from './host'
import type { Project } from './types'

type Fields = Record<string, unknown>
export interface Link {
  ask(what: string, m: Fields): Promise<Fields>
  /** Only there when this person may see everyone's drives. */
  admin?: (what: string, m?: Fields) => Promise<Fields>
  kind: 'server' | 'claude' | 'device'
}
interface Claude { use(name: string): Promise<any> }
const claude = (globalThis as { claude?: Claude }).claude
const soon = <T>(p: Promise<T> | undefined, ms: number): Promise<T | null> => Promise.race([Promise.resolve(p ?? null).catch(() => null), new Promise<null>((r) => setTimeout(() => r(null), ms))]) as Promise<T | null>
const claudeDb = claude?.use('db'), claudeUser = claude?.use('user')  // asked for early, because the answer can take a moment

const device: Store = (() => {
  const key = (p: string) => 'zino.db.' + p, memory = new Map<string, string>()
  const box = { get: (k: string) => { try { return localStorage.getItem(k) ?? memory.get(k) } catch { return memory.get(k) } }, set: (k: string, v: string) => { try { localStorage.setItem(k, v) } catch { memory.set(k, v) } }, del: (k: string) => { memory.delete(k); try { localStorage.removeItem(k) } catch { /* private window */ } }, keys: () => { try { return [...Object.keys(localStorage), ...memory.keys()] } catch { return [...memory.keys()] } } }
  return {
    get: async (p) => { const s = box.get(key(p)); return s ? JSON.parse(s) : undefined },
    set: async (p, v) => box.set(key(p), JSON.stringify(v)),
    del: async (p) => box.del(key(p)),
    list: async (p) => box.keys().filter((k) => k.startsWith(key(p) + '/') && !k.slice(key(p).length + 1).includes('/')).map((k) => [k.slice(key(p).length + 1), JSON.parse(box.get(k)!)]),
  }
})()
const shared = (db: any): Store => ({
  get: async (p) => { const s = await db.doc(p).get(); return s.exists ? JSON.parse(JSON.stringify(s.data())) : undefined },
  set: async (p, v) => { await db.doc(p).set(JSON.parse(JSON.stringify(v))) },
  del: async (p) => { await db.doc(p).delete() },
  list: async (p) => (await db.collection(p).get()).docs.map((d: any) => [d.id, JSON.parse(JSON.stringify(d.data()))]),
})
export interface Keep { get(key: string): string | null | undefined; set(key: string, value: string): void }
const page: Keep = { get: (k) => { try { return localStorage.getItem(k) } catch { return null } }, set: (k, v) => { try { localStorage.setItem(k, v) } catch { /* private window */ } } }
/** A secret only this device knows. The server turns it into the player's number. */
function secret(keep: Keep) {
  const old = keep.get('zino.player')
  if (typeof old === 'string' && /^[0-9a-f]{32}$/.test(old)) return old
  const s = [...crypto.getRandomValues(new Uint8Array(16))].map((b) => b.toString(16).padStart(2, '0')).join('')
  keep.set('zino.player', s)
  return s
}
function server(url: string, keep: Keep): Link {
  const who = secret(keep)
  const post = async (body: Fields) => {
    const r = await fetch(url, { method: 'POST', headers: { 'content-type': 'text/plain' }, body: JSON.stringify(body), signal: AbortSignal.timeout?.(20000) })
    const j = await r.json().catch(() => ({ problem: 'The challenge server did not answer properly' }))
    if (!r.ok) throw Object.assign(new Error(j.problem ?? 'The challenge server is not available'), { status: r.status })
    return j as Fields
  }
  let key = ''
  try { key = sessionStorage.getItem('zino.admin') ?? '' } catch { /* asks again */ }
  return {
    kind: 'server',
    ask: (what, m) => post({ ...m, do: what, who }),
    admin: (what, m = {}) => {
      if (what === 'key') { key = String(m.key ?? ''); try { sessionStorage.setItem('zino.admin', key) } catch { /* asks again */ } return Promise.resolve({}) }
      return post({ ...m, do: 'admin:' + what, key })
    },
  }
}
async function connect(project: Project, keep: Keep): Promise<Link> {
  const cfg = project.settings.challenge as ChallengeCfg, url = project.settings.online
  if (url && /^https?:\/\//.test(url)) return server(url, keep)
  const db = await soon<any>(claudeDb, 9000), user = db && (await soon<any>(claudeUser, 5000)), id = user && (await soon<string>(user.id(), 5000))
  if (db && id) {
    const c = new Challenge(shared(db), cfg), boss = await soon<boolean>(user.canEdit(), 5000)
    return {
      kind: 'claude', ...(boss && { admin: (what: string, m = {}) => c.admin(what, m) }),
      ask: async (what, m) => {
        try { return await c.handle(what, id, m) } catch (e) {
          if ((e as { code?: string }).code !== 'invalid_argument') throw e
          return { state: 'offline', attempt: '', problem: 'To take part, ask the owner to share this game with you as Contributor' }
        }
      },
    }
  }
  const c = new Challenge(device, cfg)
  return { kind: 'device', ask: async (what, m) => ({ ...(await c.handle(what, 'me', m)), local: 1 }), admin: (what, m = {}) => c.admin(what, m) }
}

/** Answers what game scripts ask with online() and askText(). */
export class Online {
  private link?: Promise<Link>
  /** The admin pressed "Watch", and has now seen enough. */
  onWatched = () => {}
  constructor(private h: Host, private project: () => Project, private where: HTMLElement = document.body, private system = 'web', private keep: Keep = page) {}
  get ready() { return (this.link ??= connect(this.project(), this.keep)) }
  reset() { this.link = undefined; document.getElementById('zino-type')?.remove() }

  /** True when the event was one of these. */
  handle(e: EngineEvent): boolean {
    if (e.type === 'askText') { this.type(e.title, e.text, e.most); return true }
    if (e.type !== 'online') return false
    const { type: _, do: what, ...m } = e
    if (what === 'watched') { this.h.command('online', { data: { watch: null } }); this.onWatched(); return true }
    if (!this.project().settings.challenge) { this.h.command('online', { data: { state: 'offline', problem: 'This game has no challenge' } }); return true }
    void this.ready.then((l) => l.ask(what, { from: this.system, ...m }))
      .catch((err) => ({ state: 'offline', attempt: '', problem: (err as { status?: number }).status ? (err as Error).message : 'No connection to the challenge' }))
      .then((data) => this.h.command('online', { data: { ...data, answer: what } }))
    return true
  }
  /** A text field over the game, so phones show their keyboard. */
  private type(title: string, text: string, most: number) {
    document.getElementById('zino-type')?.remove()
    const f = Object.assign(document.createElement('form'), { id: 'zino-type' }), l = document.createElement('label'), i = document.createElement('input'), b = document.createElement('button')
    f.style.cssText = 'position:absolute;left:50%;top:18%;transform:translateX(-50%);z-index:50;display:grid;grid-template-columns:1fr auto;gap:10px;padding:18px 20px 20px;width:min(440px,88vw);box-sizing:border-box;border-radius:14px;background:#120b1c;box-shadow:0 0 0 2px #fff3dc33,0 20px 60px #000a;font:600 17px/1.3 system-ui,sans-serif;color:#fff3dc'
    l.textContent = title
    l.htmlFor = i.id = 'zino-typed'
    l.style.gridColumn = '1/-1'
    i.style.cssText = 'min-width:0;font:600 19px system-ui,sans-serif;padding:11px 13px;border-radius:9px;border:2px solid #1fd1c1;background:#251a35;color:#fff3dc;outline-offset:2px;user-select:text;-webkit-user-select:text'
    b.style.cssText = 'font:700 17px system-ui,sans-serif;padding:11px 20px;border:0;border-radius:9px;background:#ffb21e;color:#120b1c'
    Object.assign(i, { value: text, maxLength: most, autocomplete: 'off', enterKeyHint: 'done' })
    b.textContent = 'OK'
    f.append(l, i, b)
    for (const t of ['keydown', 'keyup'] as const) f.addEventListener(t, (e) => { e.stopPropagation(); if (t === 'keydown' && e.key === 'Escape') end(text) })
    const end = (v: string) => { f.remove(); this.h.command('typed', { text: v, done: true }) }
    f.onsubmit = (e) => { e.preventDefault(); end(i.value.trim()) }
    this.where.append(f)
    i.focus()
    i.select()
  }
}
