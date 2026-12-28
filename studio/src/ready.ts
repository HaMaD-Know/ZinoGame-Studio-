/** The looks, pieces and ready-made screens of the UI tab. Only data: the sample games are built with it too. */
import type { Project, UiItem, UiScreen, UiType } from './types'

export type Look = Record<string, unknown>
export type Draft = Omit<Partial<UiItem>, 'id'> & { type: UiType; name: string }
export const uid = () => Math.random().toString(36).slice(2, 9)
export const freeName = (names: Iterable<string>, base: string) => { const t = new Set(names); if (!t.has(base)) return base; const stem = base.replace(/ \d+$/, ''); let i = 2; while (t.has(`${stem} ${i}`)) i++; return `${stem} ${i}` }

// ------------------------------------------------------------------ styles
/** A style dresses items by their role. What an item doesn't have a role for keeps its own look. */
export interface Style { id: string; name: string; swatch: [string, string, string]; roles: Record<string, Look>; back: string }
const style = (id: string, name: string, swatch: [string, string, string], back: string, base: Look, roles: Record<string, Look>): Style => ({ id, name, swatch, back, roles: {
  title: { ...base, ...roles.title }, text: { ...base, ...roles.text }, main: { ...base, ...roles.button, ...roles.main }, button: { ...base, ...roles.button }, small: { ...base, ...roles.button, ...roles.small }, key: { ...base, ...roles.button, ...roles.small, radius: 75 }, panel: { ...base, ...roles.panel }, bar: { ...base, ...roles.bar }, control: { ...base, ...roles.control }, count: { ...base, ...roles.count },
} })
const bare: Look = { fill: undefined, fill2: undefined, edge: undefined, line: undefined, radius: undefined, shadow: undefined, glow: undefined, raise: undefined, outline: undefined, slant: undefined, bold: undefined, color: undefined }
export const STYLES: Style[] = [
  style('arcade', 'Arcade', ['#2b1a4a', '#ff5a3c', '#ffc83d'], '#1a0f2ecc', bare, {
    title: { color: '#ffd84d', outline: 0.7, bold: 0.9, slant: 0.1 }, text: { color: '#ffffff', bold: 0.4, outline: 0.4 },
    button: { fill: '#6c4bf0', fill2: '#4b2fc4', raise: 9, radius: 26, shadow: 0.5, bold: 0.7 }, main: { fill: '#ff8a3c', fill2: '#ff4a4a' }, small: { radius: 24, raise: 7 },
    panel: { fill: '#37225c', fill2: '#241540', edge: 4, line: '#8b6cff', radius: 34, shadow: 0.8 }, bar: { fill: '#7be04f', fill2: '#38a83a', radius: 22, edge: 4, line: '#1a0f2e', bold: 0.6 }, control: { fill: '#ff6a3c', bold: 0.5 }, count: { color: '#ffffff', line: '#ffc83d', outline: 0.7, bold: 0.8 },
  }),
  style('clean', 'Clean', ['#f4f6f8', '#2166e8', '#17202c'], '#0c1420b3', bare, {
    title: { color: '#ffffff', bold: 0.6 }, text: { color: '#ffffff', bold: 0.2 },
    button: { fill: '#ffffff', color: '#17202c', radius: 16, bold: 0.4, shadow: 0.25 }, main: { fill: '#2166e8', color: '#ffffff' }, small: { fill: '#17202ca6', color: '#ffffff', shadow: undefined },
    panel: { fill: '#17202cf0', radius: 22, shadow: 0.6 }, bar: { fill: '#2f86ff', radius: 12, bold: 0.4 }, control: { fill: '#2f86ff', bold: 0.3 }, count: { color: '#ffffff', line: '#ffffff', fill: '#17202ca6', radius: 16, bold: 0.5 },
  }),
  style('neon', 'Neon', ['#07060f', '#35f0ff', '#ff3df2'], '#05040cd9', bare, {
    title: { color: '#35f0ff', bold: 0.5, outline: 0.3 }, text: { color: '#d7f9ff', bold: 0.2 },
    button: { fill: '#0b1028cc', edge: 4, line: '#35f0ff', color: '#35f0ff', glow: 0.7, radius: 14, bold: 0.4 }, main: { line: '#ff3df2', color: '#ff8df7' }, small: { glow: 0.4 },
    panel: { fill: '#0a0a1ce6', edge: 3, line: '#5a4dff', radius: 18, glow: 0.8 }, bar: { fill: '#35f0ff', fill2: '#5a4dff', radius: 8, edge: 3, line: '#35f0ff', glow: 0.35 }, control: { fill: '#ff3df2', bold: 0.3 }, count: { color: '#35f0ff', line: '#ff3df2', bold: 0.5, outline: 0.4 },
  }),
  style('wood', 'Wood', ['#5a3a20', '#e0a244', '#6f8f2f'], '#1c1208b8', bare, {
    title: { color: '#ffe3a8', outline: 0.8, bold: 0.9 }, text: { color: '#fff1d6', bold: 0.4, outline: 0.35 },
    button: { fill: '#b8763a', fill2: '#8f5426', raise: 8, radius: 14, edge: 3, line: '#4a2a12', color: '#fff1d6', bold: 0.7 }, main: { fill: '#8fb53a', fill2: '#5f8a24', line: '#2f4a10' }, small: { radius: 14, raise: 6 },
    panel: { fill: '#7a4d28', fill2: '#573417', edge: 8, line: '#3c2210', radius: 20, shadow: 0.8 }, bar: { fill: '#e0533a', fill2: '#a82c22', radius: 10, edge: 5, line: '#4a2a12', bold: 0.6 }, control: { fill: '#8fb53a', bold: 0.5 }, count: { color: '#ffe3a8', line: '#ffcf5c', outline: 0.8, bold: 0.8 },
  }),
  style('candy', 'Candy', ['#ff8fc4', '#ffffff', '#59d6c9'], '#ff8fc4a6', bare, {
    title: { color: '#ffffff', outline: 0.45, bold: 1 }, text: { color: '#7a2a5a', bold: 0.5 },
    button: { fill: '#59d6c9', fill2: '#2eb5a9', raise: 8, radius: 50, bold: 0.8, shadow: 0.3 }, main: { fill: '#ff6fb0', fill2: '#f0408c' }, small: { radius: 50, raise: 6 },
    panel: { fill: '#fff4fa', fill2: '#ffdcee', edge: 6, line: '#ffffff', radius: 48, shadow: 0.5 }, bar: { fill: '#ff6fb0', fill2: '#f0408c', radius: 30, edge: 5, line: '#ffffff', bold: 0.7 }, control: { fill: '#ff6fb0', color: '#7a2a5a', bold: 0.5 }, count: { color: '#ffffff', line: '#fff06a', outline: 0.55, bold: 0.9 },
  }),
  style('plain', 'Black and white', ['#000000', '#ffffff', '#8a8a8a'], '#000000b8', bare, {
    title: { color: '#ffffff', bold: 0.8 }, text: { color: '#ffffff', bold: 0.2 },
    button: { fill: '#00000099', edge: 3, line: '#ffffff', radius: 0, bold: 0.4 }, main: { fill: '#ffffff', color: '#000000' }, small: {},
    panel: { fill: '#000000e6', edge: 3, line: '#ffffff', radius: 0 }, bar: { fill: '#ffffff', radius: 0, edge: 3, line: '#ffffff', color: '#8a8a8a' }, control: { fill: '#ffffff' }, count: { color: '#ffffff', line: '#ffffff', bold: 0.6, outline: 0.5 },
  }),
]
export const styleOf = (p: Project) => STYLES.find((s) => s.id === p.settings.uiStyle) ?? STYLES[0]
export const tidy = <T extends object>(o: T): T => Object.fromEntries(Object.entries(o).filter(([, v]) => v !== undefined)) as T
export const dress = (i: UiItem, s: Style): UiItem => (i.role && s.roles[i.role] ? tidy({ ...i, ...s.roles[i.role], ...(i.type === 'bar' && Number(i.parts ?? 1) > 1 && i.icon ? { fill: i.fill } : {}) }) : i)
export const dressed = (k: UiScreen, s: Style): UiScreen => ({ ...k, ...(k.back && { back: s.back }), items: k.items.map((i) => dress(i, s)) })

// ------------------------------------------------------------------ things to add
const A = (name: string, x: number, y: number, w: number, h: number, pin: string, more: Look & { type: UiType }): Draft => ({ name, x, y, w, h, pin, ...more })
const title = (text: string, y = -220, size = 104, w = 1000): Draft => A('Title', 0, y, w, w < 1000 ? 100 : 130, 'c', { type: 'text', role: 'title', text, size })
const big = (name: string, y: number, more: Look, role = 'button'): Draft => A(name, 0, y, 440, 104, 'c', { type: 'button', role, text: name, size: 42, ...more })
const round = (name: string, icon: string, x: number, y: number, pin: string, more: Look = {}): Draft => A(name, x, y, 88, 88, pin, { type: 'button', role: 'small', icon, size: 50, ...more })
export interface Piece { name: string; icon: string; tip?: string; make: Draft[] }
export const PIECES: { name: string; items: Piece[] }[] = [
  { name: 'Basics', items: [
    { name: 'Words', icon: 'text', make: [A('Words', 0, 0, 400, 70, 'c', { type: 'text', role: 'text', text: 'Hello', size: 44 })] },
    { name: 'Button', icon: 'uibutton', make: [A('Button', 0, 0, 320, 96, 'c', { type: 'button', role: 'button', text: 'Button', size: 38 })] },
    { name: 'Box', icon: 'rounded', tip: 'A surface to put things on. They move along with it', make: [A('Box', 0, 0, 520, 360, 'c', { type: 'panel', role: 'panel' })] },
    { name: 'Picture', icon: 'image', make: [A('Picture', 0, 0, 240, 240, 'c', { type: 'image', color: '#ffffff' })] },
    { name: 'Bar', icon: 'uibar', tip: 'Fills up with a value', make: [A('Bar', 0, 0, 420, 44, 'c', { type: 'bar', role: 'bar', value: 0.7, size: 24 })] },
    { name: 'Dial', icon: 'uidial', make: [A('Dial', 0, 0, 200, 200, 'c', { type: 'dial', role: 'bar', value: 0.7, size: 48, thick: 20, sweep: 0.75 })] },
    { name: 'Switch', icon: 'uiswitch', make: [A('Switch', 0, 0, 480, 64, 'c', { type: 'switch', role: 'control', text: 'Switch', size: 34, value: 1 })] },
    { name: 'Slider', icon: 'tune', make: [A('Slider', 0, 0, 480, 64, 'c', { type: 'slider', role: 'control', text: 'Slider', size: 34 })] },
  ] },
  { name: 'For playing', items: [
    { name: 'Score', icon: 'coin', make: [A('Score', 24, 24, 240, 68, 'tl', { type: 'text', role: 'count', text: '{score}', icon: 'coin', size: 44, align: 'left' })] },
    { name: 'Time', icon: 'clock', make: [A('Time', 0, 24, 240, 68, 't', { type: 'text', role: 'count', text: '{time}', icon: 'clock', size: 44 })] },
    { name: 'Lives', icon: 'heart', tip: 'Shows the game value called lives', make: [A('Lives', 24, 104, 200, 56, 'tl', { type: 'bar', role: 'bar', icon: 'heart', parts: 3, from: 'lives', max: 3, value: 3, fill: '#ff3d5e' })] },
    { name: 'Health bar', icon: 'uibar', tip: 'Shows the game value called health, from 0 to 100', make: [A('Health', 0, 24, 440, 44, 't', { type: 'bar', role: 'bar', text: 'Health', from: 'health', max: 100, value: 70, size: 24 })] },
    { name: 'Speed dial', icon: 'uidial', make: [A('Speed', -28, -28, 210, 210, 'br', { type: 'dial', role: 'bar', text: '{speed}', from: 'speed', max: 200, size: 56, thick: 22, sweep: 0.75 })] },
    { name: 'Pause button', icon: 'pause', make: [round('Pause', 'pause', -24, 24, 'tr', { do: 'show', to: '@Pause' })] },
    { name: 'Touch key', icon: 'tablet', tip: 'Holds a key down for as long as it is touched', make: [A('Jump', -40, -40, 150, 150, 'br', { type: 'button', role: 'key', text: 'Jump', size: 34, do: 'key', to: 'space', radius: 75, sound: 'none' })] },
  ] },
]
export interface Ready { id: string; name: string; icon: string; tip: string; screen: Omit<UiScreen, 'id' | 'items'>; items: Draft[] }
const menu = { pause: true, back: '#000000b0', anim: 'pop' }
/** `to: '@Name'` finds its screen by name when the screen is added. */
export const READY_SCREENS: Ready[] = [
  { id: 'menu', name: 'Main menu', icon: 'home', tip: 'Opens first. The game starts with Play', screen: { name: 'Main menu', when: 'open', ...menu, anim: 'up', stagger: 0.06 }, items: [
    { ...title('{name}'), idle: 'float' }, big('Play', -30, { icon: 'play', do: 'close' }, 'main'), big('Settings', 94, { icon: 'gear', do: 'show', to: '@Settings' }), A('Best', 0, 210, 400, 60, 'c', { type: 'text', role: 'count', text: 'Best: {best}', icon: 'trophy', size: 36 }) ] },
  { id: 'display', name: 'While playing', icon: 'coin', tip: 'Score and pause button, always visible', screen: { name: 'While playing', when: 'start', anim: 'fade' }, items: [PIECES[1].items[0].make[0], PIECES[1].items[5].make[0]] },
  { id: 'pause', name: 'Pause', icon: 'pause', tip: 'Opens with Escape. The game waits', screen: { name: 'Pause', key: 'escape', ...menu }, items: [
    A('Pause box', 0, 0, 580, 600, 'c', { type: 'panel', role: 'panel' }), title('Paused', -210, 72, 480), big('Continue', -95, { icon: 'play', do: 'close' }, 'main'), big('Again', 25, { icon: 'restart', do: 'restart' }), big('Settings', 145, { icon: 'gear', do: 'show', to: '@Settings' }), A('To menu', 0, 245, 300, 60, 'c', { type: 'button', role: 'text', text: 'To the main menu', size: 28, do: 'begin' }) ] },
  { id: 'settings', name: 'Settings', icon: 'gear', tip: 'Sound, music and touch controls', screen: { name: 'Settings', ...menu }, items: [
    A('Settings box', 0, 0, 760, 560, 'c', { type: 'panel', role: 'panel' }), title('Settings', -200, 68, 600), A('Sound', 0, -85, 620, 72, 'c', { type: 'slider', role: 'control', text: 'Sound', from: 'volume', size: 36, value: 1 }), A('Music', 0, 5, 620, 72, 'c', { type: 'slider', role: 'control', text: 'Music', from: 'music', size: 36, value: 1 }),
    A('Touch', 0, 95, 440, 76, 'c', { type: 'button', role: 'button', text: 'Touch controls', icon: 'gear', size: 32, do: 'touch' }), A('Back', 0, 200, 300, 88, 'c', { type: 'button', role: 'main', text: 'Back', size: 38, do: 'close' }) ] },
  { id: 'win', name: 'You win', icon: 'trophy', tip: 'Opens when a script says: win', screen: { name: 'You win', when: 'win', ...menu, pause: false, stagger: 0.1 }, items: [
    A('Cup', 0, -190, 170, 170, 'c', { type: 'image', icon: 'trophy', color: '#ffcf3d', idle: 'swing' }), title('{title}', -50, 92), A('Points', 0, 50, 500, 70, 'c', { type: 'text', role: 'count', text: '{score}', icon: 'star', size: 50 }), big('Again', 160, { icon: 'restart', do: 'restart' }, 'main'), A('To menu', 0, 260, 300, 60, 'c', { type: 'button', role: 'text', text: 'To the main menu', size: 28, do: 'begin' }) ] },
  { id: 'lose', name: 'Game over', icon: 'close', tip: 'Opens when a script says: lose', screen: { name: 'Game over', when: 'lose', ...menu, pause: false, anim: 'down', stagger: 0.08 }, items: [
    title('{title}', -150, 104), A('Points', 0, -30, 500, 70, 'c', { type: 'text', role: 'count', text: '{score}', icon: 'star', size: 50 }), big('Try again', 90, { icon: 'restart', do: 'restart' }, 'main'), A('To menu', 0, 195, 300, 60, 'c', { type: 'button', role: 'text', text: 'To the main menu', size: 28, do: 'begin' }) ] },
  { id: 'levels', name: 'Choose a level', icon: 'grid', tip: 'One button for every scene', screen: { name: 'Levels', ...menu }, items: [title('Choose a level', -260, 72), round('Close', 'close', -24, 24, 'tr', { do: 'close' })] },
  { id: 'message', name: 'Message', icon: 'text', tip: 'Words and an OK button, to open from a script', screen: { name: 'Message', ...menu }, items: [
    A('Message box', 0, 0, 760, 380, 'c', { type: 'panel', role: 'panel' }), A('Message text', 0, -60, 660, 190, 'c', { type: 'text', role: 'text', text: 'What do you want to say?', size: 40 }), A('OK', 0, 115, 260, 88, 'c', { type: 'button', role: 'main', text: 'OK', size: 38, do: 'close' }) ] },
  { id: 'empty', name: 'Empty', icon: 'empty', tip: 'Start from nothing', screen: { name: 'Screen' }, items: [] },
]

export const listOf = (p: Project) => p.screens ?? []
export const namesIn = (p: Project) => listOf(p).flatMap((s) => s.items.map((i) => i.name))
export const made = (d: Draft, names: Set<string>, st: Style): UiItem => { const name = freeName(names, d.name); names.add(name); return dress(tidy({ ...d, id: uid(), name } as UiItem), st) }
export function withReady(p: Project, r: Ready): [Project, UiScreen] {
  const names = new Set(namesIn(p)), st = styleOf(p)
  const items = r.items.map((d) => made(d.text === '{name}' ? { ...d, text: p.name } : d, names, st))
  if (r.id === 'levels') p.scenes.slice(0, 15).forEach((c, n) => { const col = n % 5, row = Math.floor(n / 5), many = Math.min(5, p.scenes.length); items.push(made(A(c.name, (col - (many - 1) / 2) * 180, -90 + row * 150, 160, 130, 'c', { type: 'button', role: 'button', text: String(n + 1), size: 56, do: 'scene', to: c.id }), names, st)) })
  const s = dressed({ ...r.screen, id: uid(), name: freeName(listOf(p).map((k) => k.name), r.screen.name), items }, st)
  return [{ ...p, screens: [...listOf(p), s] }, s]
}
/** Buttons made before the screen they lead to find it now, and the other way round. */
export const link = (p: Project): Project => ({ ...p, screens: listOf(p).map((s) => (s.items.some((i) => String(i.to ?? '')[0] === '@') ? { ...s, items: s.items.map((i) => { const k = String(i.to ?? '')[0] === '@' && listOf(p).find((q) => q.name === i.to!.slice(1)); return k ? { ...i, to: k.id } : i }) } : s)) })
/** Puts ready-made screens into a project. Also tells which one came first. */
export function withScreens(p: Project, ids: string[]): [Project, string] {
  let first = ''
  for (const id of ids) { const [n, s] = withReady(p, READY_SCREENS.find((r) => r.id === id)!); p = n; first ||= s.id }
  return [link(p), first]
}
