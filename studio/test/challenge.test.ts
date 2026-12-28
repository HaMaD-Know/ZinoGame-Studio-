import { describe, expect, it } from 'vitest'
import { DatabaseSync } from 'node:sqlite'
import { Challenge, DAY, rankTitle, skillPoints, timePoints, type Store } from '../src/challenge'
import { CHALLENGE } from '../games/rush/challenge'
import worker from '../../service/worker.js'

const memory = (): Store & { all: Map<string, string> } => {
  const all = new Map<string, string>()
  return { all, get: async (p) => (all.has(p) ? JSON.parse(all.get(p)!) : undefined), set: async (p, v) => { all.set(p, JSON.stringify(v)) }, del: async (p) => { all.delete(p) }, list: async (p) => [...all.keys()].filter((k) => k.startsWith(p + '/') && !k.slice(p.length + 1).includes('/')).map((k) => [k.slice(p.length + 1), JSON.parse(all.get(k)!)]) }
}
/** A recording as long as a race, like the engine writes it: 17 bytes ten times a second. */
const run = (seconds: number) => 'z1:' + Buffer.alloc(17 * (Math.round(seconds * 10) + 1), 7).toString('base64')
const start = Date.UTC(2026, 0, 2)
function world() {
  const store = memory(), clock = { t: start + 3600000 }, c = new Challenge(store, CHALLENGE, () => clock.t)
  const race = async (id: string, level: string, time: number, more = {}) => {
    const a = await c.handle('begin', id, { level, car: 'Maruti Alto', color: '#6fa8d6' })
    clock.t += time * 1000 + 5000
    return { a, r: (await c.handle('finish', id, { attempt: a.attempt, time, drift: 20, tricks: 100, hits: 1, off: 0, run: run(time), ...more })) as any }
  }
  return { store, clock, c, race }
}

describe('three-day challenge', () => {
  it('opens a road each day and starts anew after three', async () => {
    const { c, clock } = world()
    await c.handle('name', 'a', { name: 'Asha' })
    const open = async () => { const s = (await c.handle('challenge', 'a', {})) as any; return [s.number, s.day, s.levels.map((l: any) => l.open).join('')] }
    expect(await open()).toEqual([1, 1, '100'])
    clock.t += DAY
    expect(await open()).toEqual([1, 2, '110'])
    clock.t += DAY
    expect(await open()).toEqual([1, 3, '111'])
    clock.t += DAY
    expect(await open()).toEqual([2, 1, '100'])
    expect(((await c.handle('begin', 'a', { level: 'neon' })) as any).problem).toContain('not open')
  })
  it('ranks by time and skill, over all roads', async () => {
    const { c, race, clock } = world()
    for (const [id, name] of [['a', 'Asha'], ['b', 'Bunty'], ['d', 'Dev']]) await c.handle('name', id, { name })
    await race('a', 'ghat', 170)
    await race('b', 'ghat', 160)
    const { r } = await race('d', 'ghat', 160.5, { drift: 60, hits: 0 })  // half a second slower, but far better sliding
    expect(r.rows.map((x: any) => [x.rank, x.name, x.title])).toEqual([[1, 'Dev', 'Champion'], [2, 'Bunty', 'Podium'], [3, 'Asha', 'Podium']])
    expect(r.done).toMatchObject({ record: 1, before: 0 })
    expect(r.me.rank).toBe(1)
    clock.t += DAY
    const later = (await race('a', 'fort', 175)).r
    expect(later.rows[0]).toMatchObject({ name: 'Asha', rank: 1, days: 2 })
    expect((await race('a', 'fort', 190)).r.done.record).toBe(0)
    expect(later.levels[1].tries).toBe(1)
  })
  it('time always matters more than skill', () => {
    expect(timePoints(172, 172)).toBe(10000)
    expect(timePoints(172, 171) - timePoints(172, 172)).toBeGreaterThan(50)
    expect(skillPoints({ drift: 9999, tricks: 9999, hits: 0, off: 0 }, 172)).toBeLessThan(3600)
    expect([1, 3, 4, 9, 40].map((r) => rankTitle(r, 100))).toEqual(['Champion', 'Podium', 'Gold', 'Gold', 'Bronze'])
  })
  it('refuses races that cannot be true', async () => {
    const { c, clock, race } = world()
    await c.handle('name', 'a', { name: 'Asha' })
    expect((await race('a', 'ghat', 40)).r.problem).toBeTruthy()                    // faster than any car
    expect((await race('a', 'ghat', 160, { run: run(90) })).r.problem).toBeTruthy()  // half the recording is missing
    const b = (await c.handle('begin', 'a', { level: 'ghat' })) as any
    clock.t += 60000
    expect(((await c.handle('finish', 'a', { attempt: b.attempt, time: 160, run: run(160) })) as any).problem).toBeTruthy()  // only a minute went by
    const { a, r } = await race('a', 'ghat', 160)
    expect(r.done.score).toBeGreaterThan(10000)
    expect(((await c.handle('finish', 'a', { attempt: a.attempt, time: 150, run: run(150) })) as any).problem).toContain('already')
    expect(((await c.handle('finish', 'b', { attempt: a.attempt, time: 150, run: run(150) })) as any).problem).toBeTruthy()
    expect(((await c.handle('finish', 'a', { attempt: '../../challenge/settings', time: 150 })) as any).problem).toBeTruthy()
  })
  it('names are clean and belong to one player', async () => {
    const { c } = world()
    expect(((await c.handle('name', 'a', { name: ' <b>Asha</b>  K ' })) as any).name).toBe('bAshab K')
    expect(((await c.handle('name', 'b', { name: 'BASHAB K' })) as any).problem).toContain('already')
    expect(((await c.handle('name', 'b', { name: '!' })) as any).problem).toContain('two letters')
    expect(((await c.handle('name', 'b', { name: 'आशा' })) as any).name).toBe('आशा')
  })
  it('sends the next better drivers as ghosts', async () => {
    const { c, race } = world()
    for (const [i, n] of ['Asha', 'Bunty', 'Chintu', 'Dev', 'Esha'].entries()) { await c.handle('name', n, { name: n }); await race(n, 'ghat', 160 + i * 3) }
    await c.handle('name', 'z', { name: 'Zoya' })
    const first = (await race('z', 'ghat', 168)).a as any
    expect(first.ghosts.map((g: any) => g.name)).toEqual(['Chintu', 'Bunty', 'Asha'])
    const again = (await c.handle('begin', 'z', { level: 'ghat' })) as any
    expect(again.ghosts.map((g: any) => g.name)).toEqual(['Chintu', 'Bunty', 'Asha'])
    expect(again.ghosts[0].run).toBe(run(166))
  })
  it('lets the admin see everything, remove, block and limit', async () => {
    const { c, race, clock, store } = world()
    await c.handle('name', 'a', { name: 'Asha' })
    await c.handle('name', 'b', { name: 'Bunty' })
    const best = (await race('a', 'ghat', 150)).a as any
    await race('a', 'ghat', 165)
    const quit = (await c.handle('begin', 'a', { level: 'ghat' })) as any
    await c.handle('finish', 'a', { attempt: quit.attempt, gaveUp: 1 })
    await race('b', 'ghat', 160)
    const list = ((await c.admin('attempts', { player: 'a' })) as any).attempts
    expect(list).toHaveLength(3)
    expect(list[0].left).toBe(true)
    expect(((await c.admin('run', { player: 'a', attempt: best.attempt })) as any).run).toBe(run(150))
    let o = (await c.admin('overview', {})) as any
    expect(o.rows.map((r: any) => [r.name, r.tries])).toEqual([['Asha', 3], ['Bunty', 1]])
    await c.admin('remove', { player: 'a', attempt: best.attempt })
    o = (await c.admin('overview', {})) as any
    expect(o.rows.map((r: any) => r.name)).toEqual(['Bunty', 'Asha'])
    expect(o.rows[1].best.ghat.time).toBe(165)
    await c.admin('block', { player: 'b', on: 1 })
    expect(((await c.handle('challenge', 'b', {})) as any).state).toBe('blocked')
    expect(((await c.admin('overview', {})) as any).blocked).toEqual([{ id: 'b', name: 'Bunty' }])
    await c.admin('block', { player: 'b' })
    await c.admin('tries', { tries: 3 })
    expect(((await c.handle('begin', 'a', { level: 'ghat' })) as any).problem).toContain('No tries')
    clock.t += 1000
    await c.admin('restart', {})
    const s = (await c.handle('challenge', 'a', {})) as any
    expect([s.number, s.day, s.rows.length, s.last[0].name]).toEqual([2, 1, 0, 'Bunty'])
    expect(((await c.admin('overview', { number: 1 })) as any).rows.filter((r: any) => r.score)).toHaveLength(2)
    expect([...store.all.keys()].every((k) => k.split('/').length % 2 === 0)).toBe(true)  // Claude's storage wants even paths
  })
})

describe('challenge server', () => {
  const db = new DatabaseSync(':memory:'), st = (sql: string, v: any[] = []): any => ({ bind: (...m: any[]) => st(sql, m), first: async () => db.prepare(sql).get(...v) ?? null, all: async () => ({ results: db.prepare(sql).all(...v) }), run: async () => db.prepare(sql).run(...v) })
  const env = { DB: { prepare: (s: string) => st(s) }, ADMIN_KEY: 'correct horse' }
  const post = async (body: object, ip = '1') => { const r = await (worker as any).fetch(new Request('http://x/', { method: 'POST', body: JSON.stringify(body), headers: { 'cf-connecting-ip': ip } }), env); return [r.status, await r.json()] as [number, any] }
  const who = 'ab'.repeat(16)
  it('knows players by their secret and keeps the admin out of reach', async () => {
    expect((await post({ do: 'challenge', who }))[1].state).toBe('name')
    expect((await post({ do: 'name', who, name: 'Asha' }))[1].state).toBe('ok')
    expect((await post({ do: 'challenge', who: 'x' }))[0]).toBe(400)
    expect((await post({ do: 'admin:overview' }))[0]).toBe(401)
    expect((await post({ do: 'admin:overview', key: 'wrong' }))[0]).toBe(401)
    const [status, o] = await post({ do: 'admin:overview', key: 'correct horse' })
    expect([status, o.rows[0].name]).toEqual([200, 'Asha'])
    expect(o.rows[0].id).not.toContain(who.slice(0, 8))
    expect(o.levels.map((l: any) => l.id)).toEqual(['ghat', 'fort', 'neon'])
  })
  it('stops floods and guessing', async () => {
    let last = 0
    for (let i = 0; i < 12; i++) last = (await post({ do: 'admin:overview', key: 'guess' + i }, '2'))[0]
    expect(last).toBe(429)
    for (let i = 0; i < 95; i++) last = (await post({ do: 'challenge', who }, '3'))[0]
    expect(last).toBe(429)
    expect((await post({ do: 'challenge', who }, '4'))[0]).toBe(200)
  })
})
