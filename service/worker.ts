/** The challenge server of a game, for Cloudflare Workers with a D1 database. `run.mjs` runs the same on any computer with Node. */
import { CHALLENGE } from '../studio/games/rush/challenge.ts'
import { Challenge, type ChallengeCfg, type Store } from '../studio/src/challenge.ts'

interface Statement { bind(...v: unknown[]): Statement; first<T>(): Promise<T | null>; all<T>(): Promise<{ results: T[] }>; run(): Promise<unknown> }
interface Env { DB: { prepare(sql: string): Statement }; ADMIN_KEY?: string; CHALLENGE?: string }

/** Which roads the challenge has. A CHALLENGE variable with the same shape replaces it, for other games. */
const GAME: ChallengeCfg = CHALLENGE

let made: Promise<unknown> | undefined
const prepared = (env: Env) => (made ??= env.DB.prepare('CREATE TABLE IF NOT EXISTS docs (parent TEXT NOT NULL, name TEXT NOT NULL, json TEXT NOT NULL, PRIMARY KEY (parent, name)) WITHOUT ROWID').run().catch((e) => { made = undefined; throw e }))
const split = (p: string) => [p.slice(0, p.lastIndexOf('/')), p.slice(p.lastIndexOf('/') + 1)]
const store = (env: Env): Store => ({
  get: async (p) => { const r = await env.DB.prepare('SELECT json FROM docs WHERE parent = ? AND name = ?').bind(...split(p)).first<{ json: string }>(); return r ? JSON.parse(r.json) : undefined },
  set: async (p, v) => { await env.DB.prepare('INSERT INTO docs (parent, name, json) VALUES (?, ?, ?) ON CONFLICT (parent, name) DO UPDATE SET json = excluded.json').bind(...split(p), JSON.stringify(v)).run() },
  del: async (p) => { await env.DB.prepare('DELETE FROM docs WHERE parent = ? AND name = ?').bind(...split(p)).run() },
  list: async (p) => (await env.DB.prepare('SELECT name, json FROM docs WHERE parent = ?').bind(p).all<{ name: string; json: string }>()).results.map((r) => [r.name, JSON.parse(r.json)]),
})
const hash = async (s: string) => [...new Uint8Array(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(s)))].map((b) => b.toString(16).padStart(2, '0')).join('')
/** At most `most` requests a minute from one address, so nobody can fill the database or guess the admin key. */
const calls = new Map<string, { at: number; n: number }>()
function tooMany(key: string, most: number) {
  const now = Date.now(), c = calls.get(key)
  if (calls.size > 5000) calls.clear()
  if (!c || now - c.at > 60000) { calls.set(key, { at: now, n: 1 }); return false }
  return ++c.n > most
}
const reply = (body: object, status = 200) => new Response(JSON.stringify(body), { status, headers: { 'content-type': 'application/json; charset=utf-8', 'cache-control': 'no-store', 'access-control-allow-origin': '*', 'access-control-allow-headers': 'content-type' } })

export default {
  async fetch(req: Request, env: Env): Promise<Response> {
    if (req.method === 'OPTIONS') return reply({})
    if (req.method !== 'POST') return reply({ ok: true, about: 'Zino challenge server. Put this address into the game in Zino Studio.' })
    const from = req.headers.get('cf-connecting-ip') ?? ''
    if (tooMany(from, 90)) return reply({ problem: 'Too many requests. Wait a minute' }, 429)
    const text = await req.text()
    if (text.length > 260000) return reply({ problem: 'Too long' }, 413)
    let m: Record<string, unknown>
    try { m = JSON.parse(text) } catch { return reply({ problem: 'Not a request' }, 400) }
    if (!m || typeof m !== 'object') return reply({ problem: 'Not a request' }, 400)
    try {
      await prepared(env)
      const c = new Challenge(store(env), env.CHALLENGE ? JSON.parse(env.CHALLENGE) : GAME), what = String(m.do ?? '')
      if (what.startsWith('admin:')) {
        if (!env.ADMIN_KEY || env.ADMIN_KEY.length < 8) return reply({ problem: 'This server has no admin key yet. Set ADMIN_KEY to at least 8 letters' }, 401)
        if (await hash(String(m.key ?? '')) !== await hash(env.ADMIN_KEY)) return tooMany('key ' + from, 8) ? reply({ problem: 'Too many wrong keys. Wait a minute' }, 429) : reply({ problem: m.key ? 'This is not the right key' : 'Type the key you chose for this server' }, 401)
        return reply(await c.admin(what.slice(6), m))
      }
      const who = String(m.who ?? '')
      if (!/^[0-9a-f]{32}$/.test(who)) return reply({ problem: 'Who is asking?' }, 400)
      return reply(await c.handle(what, (await hash(who)).slice(0, 24), m))
    } catch (e) {
      console.error(e)
      return reply({ problem: 'The challenge server has a problem. Try again later' }, 500)
    }
  },
}
