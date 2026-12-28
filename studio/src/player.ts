/** The page around an exported game: loads game.json and plays it. Built into player/player.js. */
import { Admin } from './admin'
import { dataBytes, guessQuality, Host } from './host'
import { Online } from './online'
import { goOffline, shell } from './shell'
import type { Project } from './types'

const say = (t: string) => { document.getElementById('state')!.textContent = t }
/** On phones: the whole screen, turned the way the game wants. iPhones don't offer this to web pages. */
async function wide(way?: string) {
  try {
    await document.documentElement.requestFullscreen?.({ navigationUI: 'hide' })
    if (way && way !== 'any') await (screen.orientation as unknown as { lock?: (o: string) => Promise<void> }).lock?.(way)
  } catch { /* plays in the page then */ }
}
const system = shell ? (/android/i.test(navigator.userAgent) ? 'android' : 'ios') : 'web'
async function main() {
  const canvas = document.querySelector('canvas')!, start = document.getElementById('start') as HTMLButtonElement
  const game: Project = await (await fetch('game.json')).json()
  say('Starting the engine…')
  const h = await Host.create(canvas, guessQuality())
  const key = 'zino.game.' + game.name
  const saves: Record<string, unknown> = (() => { try { return JSON.parse(shell ? shell.kept() : localStorage.getItem(key) ?? '{}') } catch { return {} } })()
  const keep = (k: string, v: unknown) => { saves[k] = v; try { const s = JSON.stringify(saves); if (shell) shell.keep(s); else localStorage.setItem(key, s) } catch { /* private window */ } }
  const online = new Online(h, () => game, document.body, system, shell && { get: (k) => saves[k] as string, set: keep })
  Object.assign(globalThis, { zinoGame: h })  // for tests and curious people
  h.onEvents = (list) => { for (const e of list) if (e.type === 'save') keep(e.key, e.value); else if (e.type === 'log' && e.kind === 'error') console.error(e.text); else online.handle(e) }
  h.command('saved', { values: Object.fromEntries(Object.entries(saves).filter(([, v]) => typeof v === 'number')) })
  for (const a of game.assets) if (a.type === 'sound') await h.addSound(a.name, dataBytes(a.data).buffer as ArrayBuffer).catch(() => {}); else h.addAsset(a.id, a.type, dataBytes(a.data))
  h.load({ ...game, assets: [] })
  say('')
  let begun = false
  const begin = () => {
    if (begun) return
    begun = true
    document.getElementById('cover')!.remove()
    if (matchMedia('(pointer: coarse)').matches) void wide(game.settings?.orientation)
    h.play()
    if (game.settings?.music) h.command('music', { name: game.settings.music, volume: game.settings.musicVolume ?? 0.5 })
  }
  start.hidden = false
  start.focus()
  start.onclick = begin
  if (game.settings?.challenge && !shell) void admin(h, online, start, begin)
}
/** The challenge's admin opens their page with a button inside Claude, and with #admin at the end of the address elsewhere. */
async function admin(h: Host, online: Online, start: HTMLButtonElement, begin: () => void) {
  const link = await online.ready
  if (!link.admin) return
  const a = new Admin(link, (watch) => { begin(); h.command('online', { data: { watch } }) })
  online.onWatched = () => void a.show()
  h.keyboard = () => !a.shown
  if (link.kind === 'claude') {
    const b = Object.assign(document.createElement('button'), { id: 'admin', textContent: 'Challenge admin', onclick: () => void a.show() })
    start.after(b)
  }
  const look = () => { if (location.hash === '#admin') void a.show() }
  addEventListener('hashchange', look)
  look()
}
main().catch((e) => say(e.message))
goOffline()
