/** The page around an exported game: loads game.json and plays it. Built into player/player.js. */
import { dataBytes, guessQuality, Host } from './host'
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
async function main() {
  const canvas = document.querySelector('canvas')!, start = document.getElementById('start') as HTMLButtonElement
  const game: Project = await (await fetch('game.json')).json()
  say('Starting the engine…')
  const h = await Host.create(canvas, guessQuality())
  const key = 'zino.game.' + game.name
  const saves = (() => { try { return JSON.parse(shell ? shell.kept() : localStorage.getItem(key) ?? '{}') } catch { return {} } })()
  h.onEvents = (list) => { for (const e of list) if (e.type === 'save') { saves[e.key] = e.value; try { const s = JSON.stringify(saves); if (shell) shell.keep(s); else localStorage.setItem(key, s) } catch { /* private window */ } } else if (e.type === 'log' && e.kind === 'error') console.error(e.text) }
  h.command('saved', { values: saves })
  for (const a of game.assets) if (a.type === 'sound') await h.addSound(a.name, dataBytes(a.data).buffer as ArrayBuffer).catch(() => {}); else h.addAsset(a.id, a.type, dataBytes(a.data))
  h.load({ ...game, assets: [] })
  say('')
  start.hidden = false
  start.focus()
  start.onclick = () => {
    document.getElementById('cover')!.remove()
    if (matchMedia('(pointer: coarse)').matches) void wide(game.settings?.orientation)
    h.play()
    if (game.settings?.music) h.command('music', { name: game.settings.music, volume: game.settings.musicVolume ?? 0.5 })
  }
}
main().catch((e) => say(e.message))
goOffline()
