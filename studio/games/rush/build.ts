/** Puts 800 Rush together: the car, the tracks and the scripts. */
import { readFileSync } from 'node:fs'
import { dirname, join } from 'node:path'
import { fileURLToPath } from 'node:url'
import type { Project, Script } from '../../src/types.ts'
import { CHALLENGE } from './challenge.ts'
import { TRACKS, type V3 } from './tracks.ts'

const here = dirname(fileURLToPath(import.meta.url))
const read = (file: string) => readFileSync(join(here, file + '.cpp'), 'utf8')
/** The outline of a track for the menu, between 0 and 1. */
function outline(t: (typeof TRACKS)[number]) {
  const p = (t.road.points as { p: V3 }[]).map((q) => [q.p[0], q.p[2]]), n = p.length, out: number[][] = []
  for (let i = 0; i < n; i++) for (const u of [0, 1 / 3, 2 / 3]) {
    const [a, b, c, d] = [-1, 0, 1, 2].map((k) => p[(i + k + n) % n])
    out.push([0, 1].map((k) => 0.5 * (2 * b[k] + (c[k] - a[k]) * u + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * u * u + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * u * u * u)))
  }
  const lo = [0, 1].map((k) => Math.min(...out.map((q) => q[k]))), hi = [0, 1].map((k) => Math.max(...out.map((q) => q[k]))), s = Math.max(hi[0] - lo[0], hi[1] - lo[1])
  return out.map((q) => q.map((v, k) => +((v - (lo[k] + hi[k]) / 2) / s + 0.5).toFixed(3)))
}
const pickOne = (name: string, type: string, values: string[]) => `${type} ${name}(int i) { ${values.slice(0, -1).map((v, i) => `if (i == ${i}) return ${v};`).join(' ')} return ${values[values.length - 1]}; }\n`
const quote = (list: string[]) => list.map((s) => JSON.stringify(s))
const facts = () => '\n// ---- the tracks\n' + pickOne('trackId', 'string', quote(TRACKS.map((t) => t.id))) + pickOne('trackName', 'string', quote(TRACKS.map((t) => t.name))) + pickOne('trackBlurb', 'string', quote(TRACKS.map((t) => t.blurb)))
const cars = () => '\n// ---- the cars\n' + pickOne('carName', 'string', quote(CARS.map((c) => c.name))) + pickOne('carShape', 'string', quote(CARS.map((c) => 'model:' + c.id))) + pickOne('carLength', 'float', CARS.map((c) => String(c.life))) + pickOne('carRide', 'float', CARS.map((c) => String(c.ride)))
const maps = () => pickOne('trackSky', 'string', quote(TRACKS.map((t) => t.card[0]))) + pickOne('trackLand', 'string', quote(TRACKS.map((t) => t.card[1]))) + pickOne('trackLine', 'vector<vec3>', TRACKS.map((t) => `{${outline(t).map(([x, y]) => `vec3(${x}, ${y}, 0)`).join(', ')}}`))
const cpp = (file: string) => '#include "zino.h"\n' + read('ui') + facts() + cars() + (file === 'garage' ? maps() : '') + '\n' + read(file)
// a model is one unit long: how long the real car is, and how far its middle is above the ground
const CARS = [{ id: 'maruti', name: 'Maruti 800', file: 'maruti-800', life: 3.39, ride: 0.72 }, { id: 'alto', name: 'Maruti Alto', file: 'maruti-alto', life: 3.48, ride: 0.745 }]
const RIDE = CARS[0].ride
const PAINTS = ['#1f5fd0', '#f2f0e8', '#e8b21e', '#2f9e57', '#8a2be2', '#ef6c1a', '#6fa8d6']
const car = (color: string, more: object, c = CARS[0]) => ({ shape: 'model:' + c.id, scale: [c.life, c.life, c.life] as V3, mat: { color }, ...more })

export function rush(): Project {
  const scripts: Script[] = []
  const script = (name: string, file: string) => { scripts.push({ id: file, name, mode: 'cpp', code: cpp(file) }); return file }
  const demo = process.env.RUSH_DEMO
  if (!demo) for (const [n, f] of [['Race', 'race'], ['Garage', 'garage']]) script(n, f)
  const scenes = TRACKS.map((t) => {
    const objects: any[] = []
    const add = (name: string, part: object, pos: V3 = [0, 0, 0]) => { objects.push({ id: objects.length + 1, name, pos, ...part }); return objects.length }
    add('Ground', { terrain: t.terrain })
    add('Road', { road: t.road })
    const start = t.road.start as number
    // the grid: eight cars in two staggered columns, the player at the back
    for (let i = 0; i < 8; i++) {
      const back = 5.6 + i * 4, side = (i % 2 ? 1 : -1) * (t.road.width as number) * 0.22, me = i === 7
      add(me ? 'Player' : `Rival ${i + 1}`, car(me ? '#c3121a' : PAINTS[i], { tag: me ? 'me' : 'rival', car: { style: 'arcade', drivable: me, topSpeed: 158, accel: 11.5, ...(demo && { pilot: me ? 1 : 0.95 - i * 0.05 }) }, onRoad: { distance: start - back, side, height: CARS[me ? 0 : i % 2].ride, tilt: true } }, CARS[me ? 0 : i % 2]))
    }
    t.objects(add)
    add('Ghost', { ...car('#bfe9ff', { visible: false, shadow: false }) }, [0, -50, 0])
    // tea for the nitro tank, and arrows that push
    for (const [d, side, n] of t.chai) for (let i = 0; i < n; i++) add('Chai', { shape: 'chai', tag: 'chai', scale: [1.15, 1.15, 1.15], onRoad: { distance: d, side: side + (i - (n - 1) / 2) * 2.6, height: 1.0 } })
    for (const [d, side] of t.pads) add('Boost arrows', { shape: 'pad', tag: 'pad', onRoad: { distance: d, side, height: 0.03, tilt: true } })
    if (!demo) add('Race', { scripts: ['race'], tag: t.id })
    return { id: t.id, name: t.name, env: t.env, objects }
  })
  if (!demo) scenes.unshift(garage())
  return { name: '800 Rush', startScene: demo || 'menu', scenes, scripts, assets: CARS.map((c) => ({ id: c.id, name: c.name, type: 'model', data: 'data:model/gltf-binary;base64,' + readFileSync(join(here, `../assets/${c.file}.glb`)).toString('base64') })), shaders: [], settings: { orientation: 'landscape', challenge: CHALLENGE } } as Project
}

/** The garage, where everything starts. */
function garage() {
  const objects: any[] = []
  const add = (name: string, part: object, pos: V3 = [0, 0, 0]) => { objects.push({ id: objects.length + 1, name, pos, ...part }); return objects.length }
  add('Floor', { shape: 'cube', scale: [40, 0.2, 40], mat: { color: '#3b3440', pattern: 'concrete', roughness: 0.12, scale: 0.3, bump: 0.25, worldUV: true } }, [0, -0.1, 0])
  add('Back wall', { shape: 'cube', scale: [30, 9, 0.3], mat: { color: '#7c4a3a', pattern: 'bricks', scale: 0.6, worldUV: true } }, [0, 4.5, -6])
  for (const x of [-11, 11]) add('Side wall', { shape: 'cube', scale: [0.3, 9, 22], mat: { color: '#6f4438', pattern: 'bricks', scale: 0.6, worldUV: true } }, [x, 4.5, 3])
  add('Ceiling', { shape: 'cube', scale: [30, 0.3, 24], mat: { color: '#1b1622', pattern: 'metal' } }, [0, 7.4, 3])
  add('Turntable', { shape: 'cylinder', scale: [5.4, 0.1, 5.4], mat: { color: '#20222a', metallic: 0.8, roughness: 0.25 } }, [0, 0.03, 0])
  add('Turntable light', { shape: 'cylinder', scale: [5.62, 0.06, 5.62], shadow: false, mat: { color: '#ffb21e', emissive: '#ffb21e', glow: 4 } }, [0, 0.02, 0])
  add('Car', { ...car('#c3121a', {}) }, [0, 0.08 + RIDE, 0])
  add('Sign', { shape: 'letters:800 RUSH', scale: [1.7, 1.7, 0.6], shadow: false, mat: { color: '#ff2e6e', emissive: '#ff2e6e', glow: 6 }, light: { color: '#ff2e6e', intensity: 26, range: 11, shadow: false } }, [1.2, 4.2, -5.6])
  for (const x of [-6.5, 0, 6.5]) add('Tube', { shape: 'cube', scale: [0.14, 0.1, 9], shadow: false, mat: { color: '#fff1d8', emissive: '#fff1d8', glow: 9 } }, [x, 7.0, 2.5])
  add('Key light', { light: { type: 'spot', color: '#fff0d8', intensity: 1500, range: 20, inner: 24, outer: 44 }, rot: [-52, -38, 0] }, [-3.4, 6.4, 4.4])
  add('Fill light', { light: { color: '#ffd9a8', intensity: 260, range: 20, shadow: false } }, [4.5, 5.2, 5.5])
  add('Front light', { light: { color: '#ffeedd', intensity: 120, range: 16, shadow: false } }, [-1.5, 2.6, 6.5])
  add('Teal light', { light: { color: '#1fd1c1', intensity: 45, range: 12, shadow: false } }, [-8.5, 2.6, -3.4])
  add('Rickshaw', { shape: 'rickshaw1', rot: [0, 145, 0] }, [7.4, 0, -2.6])
  add('Lorry', { shape: 'truck2', rot: [0, 176, 0] }, [-7.2, 0, -2.2])
  for (const [n, x, z] of [['tyres1', 4.6, -4.7], ['tyres2', 5.8, -4.9], ['barrel1', -3.9, -4.8], ['barrel2', -3.1, -5.0], ['barrel3', 3.4, -4.9], ['trafficcone', -2.4, -3.9], ['trafficcone', 9.3, 1.2]] as const) add(n[0].toUpperCase() + n.slice(1, -1), { shape: n }, [x, 0, z])
  add('Bunting', { shape: 'bunting', scale: [0.9, 0.55, 0.9] }, [0, 1.6, -4.6])
  add('Menu', { scripts: ['garage'] })
  return { id: 'menu', name: 'Garage', env: { time: 22, clouds: 0.3, exposure: 0.75, ambient: 2.4, sun: 0, bloom: 0.09, saturation: 1.12, contrast: 1.06, vignette: 0.45, fog: 0 }, objects }
}
