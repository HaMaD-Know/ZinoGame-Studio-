/** Turns ready-made programs into games. Plain functions, so tests can use them without a browser. */
import { gunzipSync } from 'fflate'

export interface Shell { data: string; icons?: { size: number; at: number }[]; names?: number[]; nameLength?: number; version?: number }
/** A square picture, 4 bytes (red, green, blue, see-through) for each pixel. */
export type Pixels = (size: number) => Uint8Array | Uint8ClampedArray
export const fromBase64 = (s: string) => Uint8Array.from(atob(s), (c) => c.charCodeAt(0))
export const open = (s: Shell) => gunzipSync(fromBase64(s.data))
export const joined = (...parts: Uint8Array[]) => {
  const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0))
  let at = 0
  for (const p of parts) { out.set(p, at); at += p.length }
  return out
}

/** One .exe file: the program with the game's icon, name and version, and the project behind it. */
export function windowsGame(shell: Shell, project: string, o: { name: string; version: string }, icon: Pixels): Uint8Array {
  const exe = open(shell), v = new DataView(exe.buffer, exe.byteOffset, exe.length), text = new TextEncoder()
  for (const { size, at } of shell.icons!) {
    const p = icon(size)
    for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {  // bitmaps in icons begin at the bottom, blue first
      const from = ((size - 1 - y) * size + x) * 4, to = at + (y * size + x) * 4
      exe[to] = p[from + 2]; exe[to + 1] = p[from + 1]; exe[to + 2] = p[from]; exe[to + 3] = p[from + 3]
    }
  }
  for (const at of shell.names!) for (let i = 0; i < shell.nameLength!; i++) v.setUint16(at + i * 2, i < shell.nameLength! - 1 ? o.name.charCodeAt(i) || 0 : 0, true)
  const n = o.version.split('.').map(Number)
  for (const at of [shell.version!, shell.version! + 8]) { v.setUint32(at, ((n[0] || 0) << 16) | (n[1] || 0), true); v.setUint32(at + 4, (n[2] || 0) << 16, true) }
  const game = text.encode(project), end = new Uint8Array(16)
  end.set(text.encode('ZINOGAME'))
  new DataView(end.buffer).setBigUint64(8, BigInt(game.length), true)
  return joined(exe, game, end)
}
