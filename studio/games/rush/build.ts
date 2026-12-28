/** Puts 800 Rush together: the car, the tracks and the scripts. */
import { readFileSync } from 'node:fs'
import { dirname, join } from 'node:path'
import { fileURLToPath } from 'node:url'
import type { Project, Script } from '../../src/types.ts'
import { TRACKS, type V3 } from './tracks.ts'

const here = dirname(fileURLToPath(import.meta.url))
const cpp = (file: string) => readFileSync(join(here, file + '.cpp'), 'utf8')
const LIFE = 3.39, RIDE = 0.72  // the model is one unit long; its middle is this far above the ground
const PAINTS = ['#1f5fd0', '#f2f0e8', '#e8b21e', '#2f9e57', '#8a2be2', '#ef6c1a', '#17b3b8']
const car = (color: string, more: object) => ({ shape: 'model:maruti', scale: [LIFE, LIFE, LIFE] as V3, mat: { color }, ...more })

export function rush(): Project {
  const scripts: Script[] = []
  const script = (name: string, file: string) => { scripts.push({ id: file, name, mode: 'cpp', code: cpp(file) }); return file }
  const demo = process.env.RUSH_DEMO
  if (!demo) for (const [n, f] of [['Race', 'race'], ['Garage', 'garage'], ['Pickup', 'pickup']]) script(n, f)
  const scenes = TRACKS.map((t) => {
    const objects: any[] = []
    const add = (name: string, part: object, pos: V3 = [0, 0, 0]) => { objects.push({ id: objects.length + 1, name, pos, ...part }); return objects.length }
    add('Ground', { terrain: t.terrain })
    add('Road', { road: t.road })
    const start = t.road.start as number
    // the grid: eight cars in two staggered columns, the player at the back
    for (let i = 0; i < 8; i++) {
      const back = 5.6 + i * 4, side = (i % 2 ? 1 : -1) * (t.road.width as number) * 0.22, me = i === 7
      add(me ? 'Player' : `Rival ${i + 1}`, car(me ? '#c3121a' : PAINTS[i], { tag: me ? 'me' : 'rival', car: { style: 'arcade', drivable: me, topSpeed: 158, accel: 11.5, ...(demo && { pilot: me ? 1 : 0.95 - i * 0.05 }) }, onRoad: { distance: start - back, side, height: RIDE, tilt: true } }))
    }
    t.objects(add)
    if (!demo) add('Race', { scripts: ['race'] })
    return { id: t.id, name: t.name, env: t.env, objects }
  })
  return { name: '800 Rush', startScene: demo || 'menu', scenes, scripts, assets: [{ id: 'maruti', name: 'Maruti 800', type: 'model', data: 'data:model/gltf-binary;base64,' + readFileSync(join(here, '../assets/maruti-800.glb')).toString('base64') }], shaders: [], settings: {} } as Project
}
