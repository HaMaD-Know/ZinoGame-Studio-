/** The three-day challenge: rules, ranks and what is kept. Runs in the game's own server, inside Claude, or on one device; only the store differs. */
export interface Store {
  get<T>(path: string): Promise<T | undefined>
  set(path: string, value: object): Promise<void>
  del(path: string): Promise<void>
  /** Everything directly below a path, with its last part as the key. */
  list<T>(path: string): Promise<[string, T][]>
}
/** What a game has to say about its challenge. It is part of the project: settings.challenge. */
export interface ChallengeCfg {
  days: number                 // how long one challenge runs; a new one starts right after it
  levels: { id: string; name: string; par: number }[]  // one opens each day; par = seconds a good drive takes
}
export interface Skill { drift: number; tricks: number; hits: number; off: number }
export interface Attempt {
  number: number; day: number; level: string; began: number; ended?: number; time?: number
  timePoints?: number; skillPoints?: number; score?: number; skill?: Skill; laps?: string; car?: string; color?: string; from?: string; left?: boolean
}
interface Best { score: number; time: number; id: string; tries: number }
interface Player { name: string; number: number; best: Record<string, Best>; car?: string; color?: string; seen: number; past?: Record<string, { score: number; days: number }> }
export interface Settings { start: number; first: number; tries: number; blocked: Record<string, string> }
export interface Row { rank: number; id: string; name: string; score: number; days: number; title: string; car?: string; color?: string; tries: number; seen: number; best: Record<string, Best> }

export const DAY = 86400000
/** Longest recording that is kept: about eight minutes of driving. */
const LONGEST = 200000
const num = (v: unknown, lo: number, hi: number) => { const n = Number(v); return Number.isFinite(n) ? Math.min(hi, Math.max(lo, n)) : lo }
export const cleanName = (s: unknown) => String(s ?? '').normalize('NFKC').replace(/[^\p{L}\p{M}\p{N} _.-]/gu, '').replace(/\s+/g, ' ').trim().slice(0, 16).trim()
/** Going faster is always worth more than tricks: at par, one second is about sixty points and a whole race of good sliding about ten seconds. */
export const timePoints = (par: number, time: number) => Math.round(num((10000 * par) / time, 0, 20000))
export function skillPoints(s: Skill, time: number) {
  const slides = Math.min(s.drift, time * 0.4) * 30, tricks = Math.min(s.tricks, 800), clean = Math.max(0, 600 - s.hits * 75 - s.off * 40)
  return Math.round(slides + tricks + clean)
}
export const rankTitle = (rank: number, of: number) => (rank === 1 ? 'Champion' : rank <= 3 ? 'Podium' : rank <= Math.max(5, of * 0.1) ? 'Gold' : rank <= Math.max(10, of * 0.35) ? 'Silver' : 'Bronze')

export class Challenge {
  constructor(private store: Store, private cfg: ChallengeCfg, private now = () => Date.now()) {}

  private async settings(): Promise<Settings> {
    const s = await this.store.get<Partial<Settings>>('challenge/settings')
    // before an admin sets anything, challenges are counted from a fixed Friday, so every device agrees without asking
    return { start: Date.UTC(2026, 0, 2), first: 1, tries: 0, blocked: {}, ...s }
  }
  private when(s: Settings) {
    const long = this.cfg.days * DAY, k = Math.max(0, Math.floor((this.now() - s.start) / long)), begin = s.start + k * long
    return { number: s.first + k, begin, end: begin + long, day: Math.min(this.cfg.levels.length, Math.floor(Math.max(0, this.now() - begin) / DAY) + 1) }
  }
  private players() { return this.store.list<Player>('players') }
  private bestOf(p: Player, number: number) { return p.number === number ? p.best : {} }
  private async table(s: Settings, number: number): Promise<Row[]> {
    const rows = (await this.players()).filter(([id]) => !s.blocked[id]).map(([id, p]) => {
      const best = this.bestOf(p, number), all = Object.values(best).filter((b) => b.score > 0), old = p.past?.[number]
      return { rank: 0, id, name: p.name, score: old?.score ?? all.reduce((a, b) => a + b.score, 0), days: old?.days ?? all.length, title: '', car: p.car, color: p.color, tries: Object.values(best).reduce((a, b) => a + b.tries, 0), seen: p.seen, best }
    }).filter((r) => r.score > 0).sort((a, b) => b.score - a.score || a.name.localeCompare(b.name))
    rows.forEach((r, i) => { r.rank = i && rows[i - 1].score === r.score ? rows[i - 1].rank : i + 1; r.title = rankTitle(r.rank, rows.length) })
    return rows
  }
  /** Moves a player to the running challenge; what they reached before stays in `past`. */
  private turn(p: Player, number: number) {
    if (p.number === number) return
    const all = Object.values(p.best).filter((b) => b.score > 0)
    if (all.length) p.past = Object.fromEntries([...Object.entries(p.past ?? {}), [String(p.number), { score: all.reduce((a, b) => a + b.score, 0), days: all.length }]].slice(-10))
    p.number = number
    p.best = {}
  }

  // ---------------------------------------------------------------- players
  async handle(what: string, id: string, m: Record<string, unknown>): Promise<Record<string, unknown>> {
    const s = await this.settings(), w = this.when(s)
    if (s.blocked[id]) return { state: 'blocked' }
    if (what === 'name') return this.name(id, m, w.number, s)
    if (what === 'begin') return this.begin(id, m, s, w)
    if (what === 'finish') return this.finish(id, m, s, w)
    return this.status(id, s, w)
  }
  private async status(id: string, s: Settings, w: ReturnType<Challenge['when']>) {
    const [rows, me, last] = await Promise.all([this.table(s, w.number), this.store.get<Player>('players/' + id), w.number > 1 ? this.table(s, w.number - 1) : []]), best = me ? this.bestOf(me, w.number) : {}
    const show = (r: Row) => ({ rank: r.rank, name: r.name, score: r.score, days: r.days, title: r.title, car: r.car ?? '', color: r.color ?? '', me: r.id === id ? 1 : 0 })
    const at = rows.findIndex((r) => r.id === id), top = rows.slice(0, 8)
    return {
      state: me?.name ? 'ok' : 'name', number: w.number, day: w.day, left: Math.max(0, Math.round((w.end - this.now()) / 1000)), next: Math.max(0, Math.round((w.begin + w.day * DAY - this.now()) / 1000)),
      limit: s.tries, name: me?.name ?? '', players: rows.length, rows: (at < 8 ? top : [...top.slice(0, 7), rows[at]]).map(show),
      me: at < 0 ? { rank: 0, score: 0, title: '' } : show(rows[at]),
      levels: this.cfg.levels.map((l, i) => ({ id: l.id, name: l.name, open: i < w.day ? 1 : 0, opens: Math.max(0, Math.round((w.begin + i * DAY - this.now()) / 1000)), score: best[l.id]?.score ?? 0, time: best[l.id]?.time ?? 0, tries: best[l.id]?.tries ?? 0, top: rows.reduce((a, r) => Math.max(a, r.best[l.id]?.score ?? 0), 0) })),
      last: last.slice(0, 3).map(show),
    }
  }
  private async name(id: string, m: Record<string, unknown>, number: number, s: Settings) {
    const name = cleanName(m.name)
    if (name.length < 2) return { state: 'name', problem: 'Use at least two letters' }
    const same = (await this.players()).some(([k, p]) => k !== id && p.name.toLowerCase() === name.toLowerCase())
    if (same) return { state: 'name', problem: 'Someone already has this name' }
    const p = (await this.store.get<Player>('players/' + id)) ?? { name, number, best: {}, seen: 0 }
    this.turn(p, number)
    await this.store.set('players/' + id, { ...p, name, seen: this.now() })
    return { problem: '', ...(await this.status(id, s, this.when(s))) }
  }
  private async begin(id: string, m: Record<string, unknown>, s: Settings, w: ReturnType<Challenge['when']>) {
    const i = this.cfg.levels.findIndex((l) => l.id === m.level), p = await this.store.get<Player>('players/' + id)
    if (!p?.name) return { attempt: '', problem: 'Choose a name first' }
    if (i < 0 || i >= w.day) return { attempt: '', problem: 'This road is not open yet' }
    this.turn(p, w.number)
    const level = this.cfg.levels[i].id, best = (p.best[level] ??= { score: 0, time: 0, id: '', tries: 0 })
    if (s.tries && best.tries >= s.tries) return { attempt: '', problem: 'No tries left on this road' }
    best.tries++
    p.seen = this.now()
    p.car = String(m.car ?? '').slice(0, 20)
    p.color = /^#[0-9a-f]{6}$/i.test(String(m.color)) ? String(m.color) : '#c3121a'
    const attempt = this.now().toString(36) + '-' + Math.random().toString(36).slice(2, 8)
    await this.store.set(`players/${id}/attempts/${attempt}`, { number: w.number, day: w.day, level, began: this.now(), car: p.car, color: p.color, from: String(m.from ?? 'web').slice(0, 12) } satisfies Attempt)
    await this.store.set('players/' + id, p)
    // the drivers just above this one ride along as ghosts; the best ones when there is no score yet
    const others = (await this.players()).filter(([k, q]) => k !== id && !s.blocked[k] && this.bestOf(q, w.number)[level]?.score > 0).map(([k, q]) => ({ k, q, b: q.best[level] })).sort((a, b) => a.b.score - b.b.score)
    const above = others.filter((o) => o.b.score > best.score), near = (best.score ? above.slice(0, 3) : above.slice(-3)), ghosts = []
    for (const o of near.length ? near : others.slice(-3)) {
      const run = await this.store.get<{ run: string }>(`players/${o.k}/runs/${o.b.id}`)
      if (run) ghosts.push({ name: o.q.name, car: o.q.car ?? '', color: o.q.color ?? '', score: o.b.score, time: o.b.time, run: run.run })
    }
    return { attempt, problem: '', ghosts }
  }
  private async finish(id: string, m: Record<string, unknown>, s: Settings, w: ReturnType<Challenge['when']>) {
    const key = String(m.attempt ?? ''), path = `players/${id}/attempts/${key}`
    if (!/^[a-z0-9]+-[a-z0-9]+$/.test(key)) return { problem: 'This race was not started here' }
    const a = await this.store.get<Attempt>(path), p = await this.store.get<Player>('players/' + id)
    if (!a || a.ended || !p) return { problem: 'This race was already counted' }
    const level = this.cfg.levels.find((l) => l.id === a.level)!, now = this.now(), run = String(m.run ?? '').slice(0, LONGEST)
    if (m.gaveUp) { await this.store.set(path, { ...a, ended: now, left: true }); return { problem: '' } }
    const time = num(m.time, 0, 3600), length = Math.max(0, Math.floor(((run.length - 3) * 3) / 4 / 17) - 1) * 0.1
    // a drive can't be faster than the clock on the wall, or than any car, and its recording has to show all of it
    if (time < level.par * 0.55 || time * 1000 > now - a.began + 3000 || Math.abs(length - time) > 2.5 || !run.startsWith('z1:')) return { problem: 'This time could not be checked, so it does not count' }
    const skill: Skill = { drift: num(m.drift, 0, time), tricks: num(m.tricks, 0, 5000), hits: num(m.hits, 0, 999), off: num(m.off, 0, time) }
    const t = timePoints(level.par, time), k = skillPoints(skill, time), score = t + k
    await this.store.set(`players/${id}/runs/${key}`, { run })
    await this.store.set(path, { ...a, ended: now, time, timePoints: t, skillPoints: k, score, skill, laps: String(m.laps ?? '').replace(/[^\d. ]/g, '').slice(0, 60) } satisfies Attempt)
    const before = (await this.table(s, w.number)).find((r) => r.id === id)?.rank ?? 0, best = p.number === a.number ? p.best[a.level] : undefined
    let record = 0
    if (best && a.number === w.number && score > best.score) { Object.assign(best, { score, time, id: key }); record = 1 }
    p.seen = now
    await this.store.set('players/' + id, p)
    return { ...(await this.status(id, s, this.when(s))), problem: a.number === w.number ? '' : 'The challenge ended before you finished', done: { score, time: t, skill: k, record, before } }
  }

  // ---------------------------------------------------------------- the admin
  async admin(what: string, m: Record<string, unknown>): Promise<Record<string, unknown>> {
    const s = await this.settings(), w = this.when(s), id = String(m.player ?? ''), key = String(m.attempt ?? '')
    if (what === 'overview') {
      const number = Number(m.number) || w.number, rows = await this.table(s, number), names = Object.fromEntries((await this.players()).map(([k, p]) => [k, p]))
      const quiet = Object.entries(names).filter(([k]) => !s.blocked[k] && !rows.some((r) => r.id === k)).map(([k, p]) => ({ rank: 0, id: k, name: p.name, score: 0, days: 0, title: '', car: p.car, tries: Object.values(this.bestOf(p, number)).reduce((a, b) => a + b.tries, 0), seen: p.seen, best: this.bestOf(p, number) }))
      return { now: this.now(), number: w.number, shown: number, begin: w.begin, end: w.end, day: w.day, tries: s.tries, levels: this.cfg.levels, rows: [...rows, ...quiet], blocked: Object.keys(s.blocked).map((k) => ({ id: k, name: names[k]?.name ?? s.blocked[k] })) }
    }
    if (what === 'attempts') {
      const list = (await this.store.list<Attempt>(`players/${id}/attempts`)).map(([k, a]) => ({ id: k, ...a })).sort((a, b) => b.began - a.began)
      return { attempts: list }
    }
    if (what === 'run') return { run: (await this.store.get<{ run: string }>(`players/${id}/runs/${key}`))?.run ?? '', attempt: await this.store.get(`players/${id}/attempts/${key}`) }
    if (what === 'remove') {
      const p = await this.store.get<Player>('players/' + id), a = await this.store.get<Attempt>(`players/${id}/attempts/${key}`)
      await this.store.del(`players/${id}/runs/${key}`)
      await this.store.del(`players/${id}/attempts/${key}`)
      if (p && a && p.best[a.level]?.id === key) {  // the next best drive counts instead
        const next = (await this.store.list<Attempt>(`players/${id}/attempts`)).filter(([, b]) => b.number === p.number && b.level === a.level && b.score).sort((x, y) => y[1].score! - x[1].score!)[0]
        Object.assign(p.best[a.level], next ? { score: next[1].score, time: next[1].time, id: next[0] } : { score: 0, time: 0, id: '' })
        await this.store.set('players/' + id, p)
      }
      return {}
    }
    if (what === 'block') {
      const blocked = { ...s.blocked }
      if (m.on) blocked[id] = (await this.store.get<Player>('players/' + id))?.name ?? '?'; else delete blocked[id]
      await this.store.set('challenge/settings', { ...s, blocked })
      return {}
    }
    if (what === 'tries') { await this.store.set('challenge/settings', { ...s, tries: Math.round(num(m.tries, 0, 1000)) }); return {} }
    if (what === 'restart') { await this.store.set('challenge/settings', { ...s, start: this.now(), first: w.number + 1 }); return {} }
    throw new Error('Unknown request')
  }
}
