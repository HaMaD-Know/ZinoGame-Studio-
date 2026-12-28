/** Everything the Add panel offers. An item is a small set of objects, sometimes with a ready-made script. */
import type { Obj, Script } from './types'
import { generate, type BlocksState } from './blocks/gen.ts'
import { mk, program } from './blocks/make.ts'

export type NewObj = Partial<Obj> & { children?: NewObj[] }
export interface Item { name: string; icon: string; tip?: string; lift?: number; make: () => NewObj; script?: { name: string; blocks: () => BlocksState }; once?: 'player' | 'terrain' }

export const blockScript = (id: string, name: string, blocks: BlocksState): Script => ({ id, name, mode: 'blocks', blocks, code: generate(blocks).code })

const shape = (name: string, shape: string, color: string, more: NewObj = {}, lift = 0.5): Item => ({ name, icon: shape, lift, make: () => ({ shape, mat: { color }, body: { type: 'static' }, ...more }) })
const scatter = (name: string, kind: string, count: number, radius: number, icon = 'tree', more = {}): Item => ({ name, icon, tip: 'Spreads over the ground. Change the amount and area on the right', make: () => ({ scatter: { kind, count, radius, seed: 1, ...more } }) })

export const SCRIPTS: Record<string, () => BlocksState> = {
  Coin: () => program(
    [mk('on_update'), mk('turn', { a: mk('arith', { a: 120, op: '×', b: mk('dt') }) })],
    [mk('on_touch'), mk('add_score', { n: 1 }), mk('play_sound', { s: 'coin' }), mk('burst', { p: 'sparkle', v: mk('position') }), mk('destroy')]),
  'Jump pad': () => program([mk('on_touch', { who: 'anything' }), mk('jump', { o: 'other', h: 5 }), mk('play_sound', { s: 'jump' }), mk('burst', { p: 'puff', v: mk('position') })]),
  Danger: () => program([mk('on_touch'), mk('camera_shake', { s: 0.4 }), mk('play_sound', { s: 'hurt' }), mk('lose', { t: 'Ouch!' })]),
  Goal: () => program([mk('on_touch'), mk('burst', { p: 'confetti', v: mk('position') }), mk('play_sound', { s: 'win' }), mk('win', { t: 'You made it!' })]),
  Lift: () => program([mk('on_start'), mk('forever', { body: [mk('glide_by', { p: [0, 4, 0], t: 2.5 }), mk('wait', { t: 1 }), mk('glide_by', { p: [0, -4, 0], t: 2.5 }), mk('wait', { t: 1 })] })]),
  Spinner: () => program([mk('on_update'), mk('turn', { a: mk('arith', { a: 90, op: '×', b: mk('dt') }) })]),
  Chaser: () => program(
    [mk('on_update'), mk('if', { c: mk('logic', { a: mk('compare', { a: mk('distance'), op: '<', b: 14 }), op: 'and', b: mk('compare', { a: mk('distance'), op: '>', b: 0.6 }) }), body: [mk('look_at'), mk('move_toward', { d: mk('arith', { a: 3, op: '×', b: mk('dt') }) })] })],
    [mk('on_touch'), mk('play_sound', { s: 'hurt' }), mk('lose', { t: 'Caught!' })]),
  Checkpoint: () => program([mk('on_touch'), mk('set_glow', { g: 4 }), mk('play_sound', { s: 'powerup' }), mk('message', { t: 'Checkpoint!', s: 1.5 }), mk('cpp', { code: 'broadcast("checkpoint");' })]),
}
const withScript = (name: string, icon: string, tip: string, make: () => NewObj, lift = 0.5): Item => ({ name, icon, tip, lift, make, script: { name, blocks: SCRIPTS[name] } })

export const CATALOG: { name: string; items: Item[] }[] = [
  {
    name: 'Characters', items: [
      { name: 'Player', icon: 'bot', tip: 'The character you control', once: 'player', make: () => ({ shape: 'bot', mat: { color: '#ff6a2b' }, player: { view: 'third' } }) },
      { name: 'Friend', icon: 'bot', tip: 'A bot that waves', make: () => ({ shape: 'bot', mat: { color: '#2f7bff' }, anim: 'wave' }) },
      { name: 'Arcade car', icon: 'car', tip: 'Drifts with Space, boosts with Shift. Best on a road', once: 'player', lift: 0.8, make: () => ({ shape: 'car', mat: { color: '#1f6fd6', shading: 'clearcoat', metallic: 0.3, roughness: 0.3 }, car: { style: 'arcade' } }) },
      { name: 'Driving car', icon: 'car', tip: 'A car you drive', once: 'player', lift: 0.8, make: () => ({ shape: 'car', mat: { color: '#e0182d', shading: 'clearcoat', metallic: 0.3, roughness: 0.3 }, car: {} }) },
      withScript('Chaser', 'bot', 'Runs after the player', () => ({ shape: 'bot', tag: 'enemy', mat: { color: '#c21f3a' }, player: { view: 'none', speed: 3 } }), 0),
    ],
  },
  {
    name: 'Gameplay', items: [
      withScript('Coin', 'coin', 'Collect it for a point', () => ({ shape: 'coin', tag: 'coin', scale: [0.8, 0.8, 0.8], mat: { color: '#ffc02e', metallic: 0.85, roughness: 0.28, glow: 0.3, emissive: '#ff9d00' }, body: { type: 'static', sensor: true } }), 1),
      withScript('Jump pad', 'pad', 'Throws you into the air', () => ({ shape: 'cylinder', scale: [1.8, 0.3, 1.8], mat: { color: '#21c7a8', glow: 1.2, emissive: '#21c7a8' }, body: { type: 'static' } }), 0.15),
      withScript('Danger', 'spike', 'Touch it and the game is over', () => ({ shape: 'cone', scale: [1, 1.2, 1], mat: { color: '#d6203a', roughness: 0.3 }, body: { type: 'static', sensor: true } }), 0.6),
      withScript('Goal', 'flag', 'Reach it to win', () => ({ shape: 'star', scale: [1.6, 1.6, 1.6], mat: { color: '#ffd84a', glow: 2.5, emissive: '#ffcf30' }, body: { type: 'static', sensor: true } }), 1.4),
      withScript('Lift', 'lift', 'A platform that goes up and down', () => ({ shape: 'rounded', scale: [3, 0.4, 3], mat: { color: '#7f8794', pattern: 'metal' }, body: { type: 'kinematic' } }), 0.2),
      withScript('Checkpoint', 'flag', 'Tells every script "checkpoint"', () => ({ shape: 'cylinder', scale: [1.6, 0.12, 1.6], mat: { color: '#6cd0ff', glow: 0.8, emissive: '#6cd0ff' }, body: { type: 'static', sensor: true } }), 0.06),
      { name: 'Trigger zone', icon: 'zone', tip: 'Invisible area that notices who enters', lift: 1.5, make: () => ({ shape: 'cube', scale: [3, 3, 3], visible: true, shadow: false, mat: { color: '#6cd0ff', opacity: 0.18 }, body: { type: 'static', sensor: true } }) },
    ],
  },
  {
    name: 'Shapes', items: [
      shape('Cube', 'cube', '#d8dade'), shape('Rounded cube', 'rounded', '#ff8a4c'), shape('Ball', 'sphere', '#4c9bff', { body: { type: 'dynamic', bounce: 0.5 } }), shape('Cylinder', 'cylinder', '#c9ccd2'),
      shape('Capsule', 'capsule', '#c9ccd2', {}, 1), shape('Cone', 'cone', '#e0b04c'), shape('Pyramid', 'pyramid', '#d9b26a'), shape('Ramp', 'wedge', '#b9bec7', { scale: [3, 1.5, 4] }, 0.75), shape('Stairs', 'stairs', '#b9bec7', { scale: [3, 2, 4] }, 1),
      shape('Arch', 'arch', '#cfc3ae', { scale: [4, 4, 1.2], mat: { color: '#cfc3ae', pattern: 'bricks' } }, 2), shape('Ring', 'torus', '#e05c8c'), shape('Gem', 'gem', '#38d6c4', { mat: { color: '#38d6c4', roughness: 0.08, metallic: 0.2 } }), shape('Heart', 'heart', '#ef3e5b'), shape('Star', 'star', '#ffd24a'),
      shape('Floor', 'plane', '#c9c4ba', { shape: 'cube', scale: [30, 1, 30], mat: { color: '#d8d2c6', pattern: 'tiles' } }, -0.5),
    ],
  },
  {
    name: 'Building', items: [
      { name: 'Crate', icon: 'cube', lift: 0.5, make: () => ({ shape: 'cube', mat: { pattern: 'planks', scale: 1 }, body: { type: 'dynamic' } }) },
      { name: 'Brick wall', icon: 'wall', lift: 1.5, make: () => ({ shape: 'cube', scale: [6, 3, 0.4], mat: { pattern: 'bricks' }, body: { type: 'static' } }) },
      { name: 'Metal platform', icon: 'plane', lift: 0.25, make: () => ({ shape: 'rounded', scale: [4, 0.5, 4], mat: { pattern: 'scifi' }, body: { type: 'static' } }) },
      { name: 'Barrel', icon: 'cylinder', lift: 0.6, make: () => ({ shape: 'cylinder', scale: [0.8, 1.2, 0.8], mat: { color: '#c0392b', pattern: 'rust' }, body: { type: 'dynamic' } }) },
      { name: 'Glass', icon: 'cube', lift: 1.5, make: () => ({ shape: 'cube', scale: [4, 3, 0.12], mat: { color: '#dff4ff', glass: true, roughness: 0.03, opacity: 0.2 }, body: { type: 'static' } }) },
      { name: 'Column', icon: 'cylinder', lift: 2, make: () => ({ shape: 'cylinder', scale: [0.8, 4, 0.8], mat: { pattern: 'marble' }, body: { type: 'static' } }) },
    ],
  },
  {
    name: 'Nature', items: [
      { name: 'Hills', icon: 'hills', tip: 'Ground you can shape with the sculpt brush', once: 'terrain', make: () => ({ pos: [0, 0, 0], terrain: { style: 'hills', size: 200, height: 14, seed: 3 } }) },
      { name: 'Island', icon: 'island', tip: 'Ground with beaches. Add a sea around it', once: 'terrain', make: () => ({ pos: [0, 0, 0], terrain: { style: 'island', size: 180, height: 17, seed: 6, shore: 0.4, snow: 60 } }) },
      { name: 'Mountains', icon: 'hills', tip: 'Snowy peaks', once: 'terrain', make: () => ({ pos: [0, 0, 0], terrain: { style: 'mountains', size: 300, height: 60, seed: 2, snow: 34 } }) },
      { name: 'Dunes', icon: 'hills', tip: 'Desert sand', once: 'terrain', make: () => ({ pos: [0, 0, 0], terrain: { style: 'dunes', size: 240, height: 10, seed: 4, low: 'sand', path: 'sand', grass: false } }) },
      { name: 'Sea', icon: 'water', make: () => ({ pos: [0, 0, 0], scale: [900, 1, 900], water: { height: 0.35, length: 16 } }) },
      { name: 'Pond', icon: 'water', make: () => ({ scale: [16, 1, 16], water: { height: 0.05, length: 5, color: '#2c6f66', clarity: 3 } }) },
      scatter('Trees', 'trees', 60, 60, 'tree', { clear: 6 }), scatter('Pines', 'pines', 60, 60, 'pine', { clear: 6 }), scatter('Palms', 'palms', 40, 60, 'palm'), scatter('Bushes', 'bushes', 60, 50, 'bush'),
      scatter('Rocks', 'rocks', 50, 60, 'rock1', { slope: 0.7 }), scatter('Flowers', 'flowers', 160, 40, 'flower'), scatter('Mushrooms', 'mushrooms', 60, 40, 'mushroom'), scatter('Crystals', 'crystals', 40, 40, 'gem'),
      { name: 'One tree', icon: 'tree', make: () => ({ shape: 'tree:0:3', body: { type: 'static' } }) },
    ],
  },
  {
    name: 'Roads', items: [
      { name: 'Race track', icon: 'road', tip: 'A closed road with bends. Change its points on the right', make: () => ({ pos: [0, 0, 0], road: { follow: true, start: 20, lean: 6, points: [[-50, 1, 45], [10, 1, 48], [52, 1, 30], [48, 1, -8], [14, 1, -14], [6, 1, -40], [-30, 1, -52], [-60, 1, -30], [-46, 1, 4], [-68, 1, 26]] } }) },
      { name: 'Country road', icon: 'road', tip: 'From one place to another', make: () => ({ pos: [0, 0, 0], road: { follow: true, closed: false, width: 8, kerbs: false, points: [[-70, 0.5, 20], [-30, 0.5, 4], [0, 0.5, 14], [34, 0.5, -6], [70, 0.5, 0]] } }) },
      { name: 'Street lamps', icon: 'light', tip: 'Along the road', make: () => ({ scatter: { kind: 'streetlight1', road: true, near: 2.7, far: 2.7, every: 30 } }) },
      { name: 'Houses', icon: 'wall', tip: 'Along the road', make: () => ({ scatter: { kind: 'house', road: true, near: 8, far: 26, count: 14 } }) },
      { name: 'City', icon: 'wall', tip: 'Towers along the road that light up at night', make: () => ({ scatter: { kind: 'tower', road: true, near: 9, far: 26, count: 40 } }) },
      ...([['Start arch', 'gantry'], ['Cone', 'trafficcone'], ['Hay bale', 'hay'], ['Oil barrel', 'barrel1'], ['Tyre stack', 'tyres1'], ['Grandstand', 'stand1'], ['Tea stall', 'shop1'], ['Painted lorry', 'truck1'], ['Rickshaw', 'rickshaw1'], ['Temple', 'temple1'], ['Fort gate', 'fort3'], ['Palace', 'palace1'], ['Billboard', 'billboard1'], ['Camel', 'camel'], ['Cow', 'cow1'], ['Glass of tea', 'chai']] as const).map(([name, shape]): Item => ({ name, icon: 'cube', lift: name === 'Glass of tea' ? 0.6 : 0, make: () => ({ shape, body: { type: ['Cone', 'Hay bale', 'Oil barrel'].includes(name) ? 'dynamic' : 'static' } }) })),
    ],
  },
  {
    name: 'Light', items: [
      { name: 'Lamp', icon: 'light', tip: 'Shines in every direction', lift: 3, make: () => ({ light: { type: 'point', color: '#ffd9a0', intensity: 30, range: 14 } }) },
      { name: 'Spotlight', icon: 'spot', tip: 'Shines in one direction', lift: 6, make: () => ({ rot: [-90, 0, 0], light: { type: 'spot', color: '#fff1d6', intensity: 120, range: 22, inner: 18, outer: 32 } }) },
      { name: 'Glowing ball', icon: 'sphere', lift: 1, make: () => ({ shape: 'sphere', scale: [0.5, 0.5, 0.5], mat: { color: '#ffb35c', emissive: '#ff9a3c', glow: 8 }, light: { type: 'point', color: '#ff9a3c', intensity: 18, range: 9 } }) },
      { name: 'Neon tube', icon: 'cylinder', lift: 1.5, make: () => ({ shape: 'capsule', scale: [0.14, 1.5, 0.14], mat: { color: '#ff3d8b', emissive: '#ff3d8b', glow: 9 }, light: { type: 'point', color: '#ff3d8b', intensity: 14, range: 8, shadow: false } }) },
    ],
  },
  {
    name: 'Effects', items: [
      { name: 'Camp fire', icon: 'fire', lift: 0.1, make: () => ({ particles: { preset: 'fire' }, light: { type: 'point', color: '#ff8a30', intensity: 30, range: 12 }, sound: { name: 'fire', volume: 0.6, range: 14 } }) },
      ...['smoke', 'sparks', 'magic', 'steam', 'snow', 'rain', 'leaves', 'fireflies', 'bubbles', 'hearts'].map((p): Item => ({ name: p[0].toUpperCase() + p.slice(1), icon: 'spark', lift: ['snow', 'rain', 'leaves'].includes(p) ? 9 : 0.5, make: () => ({ particles: { preset: p, spread: ['snow', 'rain', 'leaves', 'fireflies'].includes(p) ? 1 : 1 } }) })),
    ],
  },
  {
    name: 'Other', items: [
      { name: 'Text', icon: 'text', lift: 2, make: () => ({ text: { text: 'Hello!', size: 0.5, color: '#ffffff' } }) },
      { name: 'Sound', icon: 'sound', lift: 1, make: () => ({ sound: { name: 'wind', loop: true, autoplay: true, range: 25 } }) },
      { name: 'Camera', icon: 'camera', tip: 'Replaces the normal camera while playing', lift: 5, make: () => ({ rot: [-20, 0, 0], camera: { fov: 60 } }) },
      { name: 'Empty', icon: 'empty', tip: 'Holds other objects, or a script for the whole game', make: () => ({}) },
    ],
  },
]
