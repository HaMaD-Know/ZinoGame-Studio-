/** The challenge admin's page: who takes part, every attempt, and watching any of them drive. */
import type { Attempt, ChallengeCfg, Row } from './challenge'
import type { Link } from './online'

type Drive = Attempt & { id: string }
interface Overview { now: number; number: number; shown: number; begin: number; end: number; day: number; tries: number; levels: ChallengeCfg['levels']; rows: Row[]; blocked: { id: string; name: string }[] }
const CSS = `
#zino-admin{position:fixed;inset:0;z-index:60;overflow:auto;background:#140d1f;color:#f6ecdc;font:16px/1.45 system-ui,sans-serif;user-select:text;-webkit-user-select:text;overscroll-behavior:contain}
#zino-admin *{box-sizing:border-box}
#zino-admin main{max-width:1180px;margin:0 auto;padding:22px clamp(14px,3vw,32px) 60px}
#zino-admin header{display:flex;flex-wrap:wrap;align-items:center;gap:8px 18px}
#zino-admin h2{font-size:27px;line-height:1.2;margin:0;flex:1 1 260px;text-wrap:balance}
#zino-admin h3{font-size:19px;margin:26px 0 8px}
#zino-admin p{margin:4px 0 0;color:#c9b9cf}
#zino-admin button,#zino-admin select,#zino-admin input{font:600 15px system-ui,sans-serif;color:#f6ecdc;background:#2b1e3d;border:1px solid #55426d;border-radius:8px;padding:9px 14px;min-height:40px}
#zino-admin button{cursor:pointer}
#zino-admin button:hover{background:#3a2a52}
#zino-admin button.watch{background:#ffb21e;border-color:#ffb21e;color:#140d1f}
#zino-admin button.risk{color:#ff9db8}
#zino-admin :focus-visible{outline:3px solid #1fd1c1;outline-offset:2px}
#zino-admin .set{display:flex;flex-wrap:wrap;align-items:end;gap:12px 20px;margin:18px 0 0;padding:14px 0;border-block:1px solid #3a2b4e}
#zino-admin .set label{display:grid;gap:4px;font-size:14px;color:#c9b9cf}
#zino-admin .set input{width:130px}
#zino-admin .wide{overflow-x:auto;margin-top:18px}
#zino-admin table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}
#zino-admin th{font-size:14px;font-weight:600;color:#c9b9cf;text-align:left;padding:6px 10px;white-space:nowrap}
#zino-admin td{padding:9px 10px;border-top:1px solid #33264a;white-space:nowrap}
#zino-admin .n{text-align:right}
#zino-admin td small{display:block;color:#c9b9cf;font-size:14px}
#zino-admin tr.open>td{background:#22172f}
#zino-admin .who{display:flex;align-items:center;gap:10px;font-weight:700}
#zino-admin .who i{width:14px;height:22px;border-radius:4px;flex:none}
#zino-admin .first{color:#ffb21e}
#zino-admin .drives{padding:4px 0 16px;white-space:normal}
#zino-admin .note{padding:14px 0;color:#c9b9cf}
#zino-admin .bad{color:#ff9db8}
@media (max-width:640px){#zino-admin td,#zino-admin th{padding-inline:7px}}`
const clock = (t = 0) => (t > 0 ? `${Math.floor(t / 60)}:${(t % 60).toFixed(2).padStart(5, '0')}` : '–')
const when = (t: number) => (t ? new Date(t).toLocaleString(undefined, { weekday: 'short', hour: '2-digit', minute: '2-digit' }) : '–')
const left = (ms: number) => { const m = Math.max(0, Math.floor(ms / 60000)); return `${Math.floor(m / 1440)} d ${Math.floor((m % 1440) / 60)} h ${m % 60} min` }
type Kid = Node | string | false | undefined
function el<K extends keyof HTMLElementTagNameMap>(tag: K, more: Record<string, unknown> = {}, ...kids: Kid[]): HTMLElementTagNameMap[K] {
  const e = Object.assign(document.createElement(tag), more)
  e.append(...kids.filter((k): k is Node | string => !!k))
  return e
}
const FROM: Record<string, string> = { web: 'Website', windows: 'Windows', android: 'Android', ios: 'iPhone or iPad' }

export class Admin {
  private root?: HTMLElement
  private open = ''   // the player whose drives are shown
  private number = 0  // 0 = the running challenge
  constructor(private link: Link, private watch: (d: Record<string, unknown>) => void) {}
  close() { this.root?.remove(); this.root = undefined }
  get shown() { return !!this.root }

  async show() {
    this.root ??= document.body.appendChild(el('div', { id: 'zino-admin' }, el('style', { textContent: CSS })))
    this.root.setAttribute('role', 'dialog')
    this.root.setAttribute('aria-label', 'Challenge admin')
    this.paint(el('p', { className: 'note', role: 'status' }, 'Loading…'))
    await this.load()
  }
  private paint(...kids: Kid[]) {
    this.root!.querySelector('main')?.remove()
    this.root!.append(el('main', {}, ...kids))
  }
  private closer() { return el('button', { onclick: () => this.close() }, 'Close') }
  private problem(e: Error & { status?: number }) {
    if (e.status === 401 && this.link.kind === 'server') return this.askKey(e.message)
    this.paint(el('header', {}, el('h2', {}, 'Challenge admin'), this.closer()), el('p', { className: 'note bad', role: 'alert' }, e.message || 'The challenge could not be loaded'), el('button', { onclick: () => void this.show() }, 'Try again'))
  }
  private askKey(why: string) {
    const i = el('input', { type: 'password', id: 'zino-key', autocomplete: 'current-password' })
    this.paint(el('header', {}, el('h2', {}, 'Challenge admin'), this.closer()),
      el('form', { className: 'set', onsubmit: (e: Event) => { e.preventDefault(); void this.link.admin!('key', { key: i.value }).then(() => this.show()) } }, el('label', { htmlFor: 'zino-key' }, 'Admin key', i), el('button', {}, 'Open')),
      el('p', { className: 'note' }, why))
    i.focus()
  }
  /** Runs a request, then shows everything anew. */
  private async run(what: string, m: Record<string, unknown> = {}) { try { await this.link.admin!(what, m); await this.load() } catch (e) { this.problem(e as Error) } }
  /** A button that has to be pressed twice. */
  private sure(text: string, ask: string, f: () => void) {
    const b = el('button', { className: 'risk' }, text)
    let armed = 0
    b.onclick = () => { if (armed) { clearTimeout(armed); f() } else { b.textContent = ask; armed = window.setTimeout(() => { armed = 0; b.textContent = text }, 4000) } }
    return b
  }

  private async load() {
    let o: Overview, drives: Drive[] = []
    try {
      o = (await this.link.admin!('overview', this.number ? { number: this.number } : {})) as unknown as Overview
      if (this.open) drives = ((await this.link.admin!('attempts', { player: this.open })) as { attempts: Drive[] }).attempts
    } catch (e) { return this.problem(e as Error) }
    if (!this.root) return
    const y = this.root.scrollTop, running = o.shown === o.number, tries = el('input', { type: 'number', min: '0', max: '1000', value: String(o.tries), id: 'zino-tries' })
    const pick = el('select', { id: 'zino-number', onchange: () => { this.number = +pick.value; void this.load() } }, ...Array.from({ length: Math.min(10, o.number) }, (_, i) => el('option', { value: String(i ? o.number - i : 0), selected: o.shown === o.number - i }, i ? `Challenge ${o.number - i}` : `Challenge ${o.number}, running`)))
    const rows = o.rows.flatMap((r) => {
      const wide = 5 + o.levels.length, on = this.open === r.id
      return [
        el('tr', { className: on ? 'open' : '' },
          el('td', { className: 'n' + (r.rank === 1 ? ' first' : '') }, r.rank ? String(r.rank) : '–'),
          el('td', {}, el('div', { className: 'who' }, r.color ? el('i', { style: `background:${/^#[0-9a-f]{6}$/i.test(r.color) ? r.color : '#888'}` }) : '', el('span', {}, r.name, el('small', {}, [r.title, r.car].filter(Boolean).join(', ') || 'No finished race yet')))),
          el('td', {}, el('button', { ariaExpanded: String(on), onclick: () => { this.open = on ? '' : r.id; void this.load() } }, on ? 'Hide attempts' : 'Show attempts')),
          el('td', { className: 'n' }, el('b', {}, r.score ? r.score.toLocaleString() : '–')),
          ...o.levels.map((l) => el('td', { className: 'n' }, r.best[l.id]?.score ? r.best[l.id].score.toLocaleString() : '–', el('small', {}, r.best[l.id]?.score ? clock(r.best[l.id].time) : ''))),
          el('td', { className: 'n' }, String(r.tries), el('small', {}, when(r.seen)))),
        on && el('tr', { className: 'open' }, el('td', { colSpan: wide, className: 'drives' }, this.drives(r, drives.filter((d) => d.number === o.shown), o.levels))),
      ]
    })
    this.paint(
      el('header', {},
        el('div', { style: 'flex:1 1 300px' }, el('h2', {}, `Challenge ${o.shown}`), el('p', {}, running ? `Day ${o.day} of ${o.levels.length}. Ends in ${left(o.end - o.now)}.` : 'This challenge is over.')),
        el('button', { onclick: () => void this.load() }, 'Refresh'), this.closer()),
      this.link.kind === 'device' && el('p', {}, 'This copy of the game is not connected to a server, so you only see drives from this device.'),
      el('div', { className: 'set' },
        el('label', { htmlFor: 'zino-number' }, 'Show', pick),
        el('label', { htmlFor: 'zino-tries' }, 'Tries per road, 0 = no limit', tries),
        el('button', { onclick: () => void this.run('tries', { tries: +tries.value }) }, 'Save tries'),
        this.sure('Start a new challenge now', 'Press again to end this one', () => { this.number = 0; void this.run('restart') })),
      o.rows.length
        ? el('div', { className: 'wide' }, el('table', {}, el('thead', {}, el('tr', {}, el('th', { className: 'n' }, 'Rank'), el('th', {}, 'Player'), el('th', {}), el('th', { className: 'n' }, 'Score'), ...o.levels.map((l) => el('th', { className: 'n' }, l.name)), el('th', { className: 'n' }, 'Attempts'))), el('tbody', {}, ...rows.filter((r): r is HTMLTableRowElement => !!r))))
        : el('p', { className: 'note' }, 'Nobody has raced yet. Players appear here as soon as they start their first race.'),
      o.blocked.length > 0 && el('h3', {}, 'Blocked players'),
      ...o.blocked.map((b) => el('p', {}, b.name + ' ', el('button', { onclick: () => void this.run('block', { player: b.id }) }, 'Unblock'))))
    this.root.scrollTop = y
  }
  private drives(r: Row, list: Drive[], levels: ChallengeCfg['levels']) {
    if (!list.length) return el('p', { className: 'note' }, 'No attempts in this challenge.')
    const n = (v = 0) => Math.round(v).toLocaleString(), start = (d: Drive) => {
      void this.link.admin!('run', { player: r.id, attempt: d.id }).then((a) => {
        if (!a.run) throw new Error('The recording of this race is gone')
        this.close()
        this.watch({ run: a.run, level: d.level, name: r.name, car: d.car ?? '', color: d.color ?? '', time: d.time, score: d.score, laps: d.laps ?? '', timePoints: d.timePoints, skillPoints: d.skillPoints })
      }).catch((e) => this.problem(e))
    }
    return el('div', {}, el('table', {},
      el('thead', {}, el('tr', {}, el('th', {}), ...['Started', 'Road'].map((t) => el('th', {}, t)), ...['Time', 'Score', 'Time points', 'Skill points', 'Sliding', 'Knocks', 'Off the road'].map((t) => el('th', { className: 'n' }, t)), el('th', {}, 'Played on'), el('th', {}))),
      el('tbody', {}, ...list.map((d) => el('tr', {},
        el('td', {}, d.score ? el('button', { className: 'watch', onclick: () => start(d) }, 'Watch') : ''),
        el('td', {}, when(d.began)), el('td', {}, levels.find((l) => l.id === d.level)?.name ?? d.level),
        ...(d.score ? [clock(d.time), n(d.score), n(d.timePoints), n(d.skillPoints), n(d.skill?.drift) + ' s', n(d.skill?.hits), n(d.skill?.off) + ' s'].map((t) => el('td', { className: 'n' }, t)) : [el('td', { colSpan: 7 }, d.left ? 'Gave up' : Date.now() - d.began < 900000 ? 'Racing now, or closed the game' : 'Closed the game')]),
        el('td', {}, FROM[d.from ?? 'web'] ?? 'Website'),
        el('td', {}, this.sure('Remove', 'Press again to remove', () => void this.run('remove', { player: r.id, attempt: d.id }))))))),
      el('p', { style: 'margin-top:12px' }, this.sure(`Block ${r.name}`, 'Press again to block', () => { this.open = ''; void this.run('block', { player: r.id, on: 1 }) })))
  }
}
