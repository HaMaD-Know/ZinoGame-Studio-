/** The three tracks of 800 Rush: where the road runs, and what stands beside it. */
export type V3 = [number, number, number]
export interface Track {
  id: string; name: string; blurb: string; laps: number
  env: Record<string, unknown>
  terrain: Record<string, unknown>
  road: Record<string, unknown>
  /** Colours of its card in the menu: sky and land. */
  card: [string, string]
  /** Glasses of tea: distance, side, how many. */
  chai: [number, number, number][]
  /** Arrows that push: distance, side. */
  pads: [number, number][]
  ramps: [number, number][]
  objects: (o: Add) => void
}
type Part = Record<string, unknown>
export type Add = (name: string, part: Part, pos?: V3) => number

/** Things that stand along the road. `near` and `far` count from its edge. */
const along = (o: Add) => (name: string, kind: string, near: number, far: number, more: Part = {}) => o(name, { scatter: { kind, road: true, near, far, ...more } })
const at = (o: Add) => (name: string, shape: string, distance: number, more: Part = {}, part: Part = {}) => o(name, { shape, onRoad: { distance, ...more }, body: { type: 'static' }, ...part })
/** Loose things to crash through. */
export const loose = (o: Add) => (shape: string, distance: number, side: number, mass: number, turn = 0) => o(shape[0].toUpperCase() + shape.slice(1).replace(/\d/, ''), { shape, tag: 'loose', onRoad: { distance, side, turn, height: 0.06 }, body: { type: 'dynamic', mass, friction: 0.7, bounce: 0.25, drag: 0.1 } })

const pts = (list: number[][], up = 1) => list.map(([x, y, z, ...more]) => ({ p: [x, +(y * up).toFixed(2), z], ...((more as unknown[])[0] as object) }))

export const TRACKS: Track[] = [
  // ---------------------------------------------------------------- hills in the morning mist
  {
    id: 'ghat', name: 'Misty Ghats', blurb: 'Hairpins, tea gardens and a tunnel through the hill', laps: 3, card: ['#9cc4d8', '#3f6b35'],
    chai: [[250, 0, 3], [640, 2, 2], [860, -2, 3], [1180, 0, 3], [1560, -2, 2], [1880, 1, 3]], pads: [[340, -2.6], [800, 2.6], [1330, 0], [1960, 2]], ramps: [],
    env: { time: 7.9, azimuth: 118, clouds: 0.5, haze: 1.1, fog: 0.0042, fogFalloff: 0.045, fogBase: 8, fogColor: '#f3f6ff', wind: 0.4, saturation: 1.1, contrast: 1.06, bloom: 0.08, shadowDistance: 130, exposure: 0.15, ambient: 1.1 },
    terrain: { style: 'mountains', size: 900, height: 95, seed: 11, res: 385, detail: 0.62, low: 'grass', slope: 'rock', path: 'dirt', peak: 'grass', slopeLimit: 0.42, grassHeight: 0.5, grassA: '#4e6b1e', grassB: '#93a83c' },
    road: {
      width: 12.5, blend: 34, lean: 7, start: 96, rail: 'stone', kerb: '#b8860b',
      points: pts([
        [-60, 12, 210], [40, 12, 214], [150, 14, 196], [232, 20, 142], [252, 28, 62], [208, 36, 2], [138, 41, -14], [100, 47, -58], [134, 53, -104], [208, 59, -120], [258, 66, -170], [226, 72, -238],
        [146, 75, -256], [58, 74, -232], [-12, 69, -190], [-78, 64, -196, { kind: 'tunnel' }], [-158, 58, -222], [-226, 51, -196, { kind: 'ground' }], [-250, 43, -122], [-206, 37, -62, { kind: 'bridge' }], [-136, 32, -30], [-92, 28, 18, { kind: 'ground' }],
        [-126, 25, 72], [-202, 21, 92], [-246, 16, 148], [-206, 12.5, 200],
      ]),
    },
    objects: (o) => {
      const line = along(o), put = at(o)
      line('Forest above', 'pines', 9, 80, { count: 420, seed: 4, size: 1.9 })
      line('Broad trees', 'trees', 8, 60, { count: 170, seed: 9, size: 1.7 })
      o('Far forest', { scatter: { kind: 'forest', count: 620, radius: 430, seed: 21, size: 2.2, keep: 26, slope: 0.5 } })
      line('Tea garden', 'teabush', 6, 46, { from: 1180, to: 1560, count: 330, seed: 3, face: true, solid: false })
      line('Tea by the start', 'teabush', 9, 40, { from: 250, to: 470, count: 160, seed: 13, solid: false })
      line('Bushes', 'bushes', 3.4, 22, { count: 260, seed: 6 })
      line('Flowers', 'flowers', 3, 16, { count: 300, seed: 8 })
      line('Boulders', 'rocks', 5, 40, { count: 130, seed: 5, size: 1.8 })
      line('Lamps', 'streetlight1', 2.7, 2.7, { every: 46, from: 10, to: 330, side: 'left' })
      line('Village houses', 'house', 11, 26, { from: 10, to: 260, count: 13, seed: 2 })
      line('Hill houses', 'house', 13, 40, { from: 1250, to: 1600, count: 7, seed: 22 })
      line('Tea stalls', 'shop', 4.6, 6, { from: 120, to: 250, count: 6, seed: 5, side: 'right' })
      line('Milestones', 'milestone', 2.0, 2.0, { every: 160, from: 40, side: 'left', solid: false })
      line('Power poles', 'pole', 7, 7, { every: 44, from: 300, to: 700, side: 'left' })
      line('Lorries', 'truck', 5.5, 7, { from: 260, to: 460, count: 3, seed: 7, face: false })
      line('Fans', 'crowd', 3.4, 4.2, { every: 15, from: 40, to: 135, side: 'right', solid: false })
      put('Stand', 'stand1', 74, { edge: -9, turn: 90 }); put('Stand 2', 'stand2', 104, { edge: -9, turn: 90 })
      put('Start arch', 'gantry', 96, { height: 0 })
      put('Temple', 'temple1', 905, { edge: 22, turn: -90 }); put('Small temple', 'temple2', 1180, { edge: -16, turn: 90 })
      for (const [d, n] of [[18, 1], [150, 1], [168, 1], [880, 1], [930, 1]]) put('Bunting', 'bunting', d, {}, { body: undefined })
      const loop = loose(o)
      for (const [d, s] of [[236, 4.6], [239, 5], [242, 5.3], [620, -5], [623, -5.2], [626, -5], [1010, 5], [1013, 5.2], [1390, -5], [1393, -4.6], [1396, -5]]) loop('trafficcone', d, s, 4)
      for (const [d, s] of [[470, 5.4], [472, 5.4], [471, 4.6], [1275, -5.4], [1277, -5.2]]) loop('hay', d, s, 60, d * 7)
      for (const [d, s] of [[770, -5.4], [772, -5.2], [1460, 5.2], [1462, 5.4]]) loop('barrel1', d, s, 28)
    },
  },
  // ---------------------------------------------------------------- the desert at sunset
  {
    id: 'fort', name: 'Desert Fort', blurb: 'Flat out over the dunes and through the old gates', laps: 3, card: ['#ff9e4f', '#a5522a'],
    chai: [[290, 0, 3], [620, 3, 3], [930, -2, 2], [1190, 0, 3], [1560, 2, 3], [1980, -2, 3]], pads: [[400, 3], [780, -3], [1240, 0], [1650, 3], [2160, 0]], ramps: [[2050, 3.6]],
    env: { time: 17.35, azimuth: 64, clouds: 0.28, haze: 1.7, fog: 0.0030, fogFalloff: 0.05, fogBase: 0, fogColor: '#ffd9a8', wind: 0.6, saturation: 1.12, contrast: 1.08, warmth: 0.12, bloom: 0.10, shadowDistance: 150, exposure: 0.1, ground: '#c79a5e' },
    terrain: { style: 'dunes', size: 1000, height: 17, seed: 6, res: 385, detail: 0.8, low: 'sand', slope: 'sand', path: 'sand', peak: 'sand', grass: false, scale: 0.18 },
    road: {
      width: 15, blend: 26, lean: 8, start: 110, rail: 'metal', kerb: '#c0281c',
      points: pts([
        [-90, 6, 230], [30, 6, 232], [170, 7, 226], [276, 9, 176], [318, 12, 84], [280, 10, 0], [204, 8, -44], [150, 12, -104], [186, 9, -172], [262, 7, -224], [252, 7, -300], [150, 8, -330, { width: 14 }],
        [40, 9, -300], [-30, 10, -236, { width: 13 }], [-92, 10, -170], [-176, 11, -150], [-238, 13, -196], [-318, 14, -178, { width: 15 }], [-338, 10, -92], [-286, 14, -22], [-206, 8, 18], [-196, 7, 84], [-262, 7, 134], [-270, 6.5, 200], [-200, 6, 232],
      ]),
    },
    objects: (o) => {
      const line = along(o), put = at(o)
      line('Rocks', 'rocks', 10, 90, { count: 150, seed: 5, size: 3.2, color: '#d9a066' })
      line('Dry bushes', 'bushes', 5, 50, { count: 170, seed: 6, size: 0.8, color: '#c9b36a' })
      line('Palms', 'palms', 6, 26, { count: 60, seed: 3, from: 0, to: 330, size: 1.5 })
      line('Oasis palms', 'palms', 6, 30, { count: 50, seed: 8, from: 1380, to: 1650, size: 1.6 })
      line('Camels', 'camel', 7, 26, { count: 12, seed: 2, face: false })
      line('Fort wall', 'fort1', 9, 9, { every: 16, from: 1010, to: 1370, seed: 4 })
      line('Fort towers', 'fort2', 13, 13, { every: 96, from: 1004, to: 1390, seed: 4 })
      line('Palaces', 'palace', 34, 46, { from: 1040, to: 1340, count: 6, seed: 9 })
      line('Bazaar', 'shop', 3.6, 4.4, { every: 13, from: 1060, to: 1200, seed: 6 })
      line('Fans', 'crowd', 3.2, 4, { every: 14, from: 40, to: 150, side: 'right', solid: false })
      line('Flags', 'flags', 2.8, 2.8, { every: 24, from: 0, to: 300, solid: false })
      line('Lorries', 'truck', 7, 12, { count: 5, seed: 12, from: 200, to: 900, face: false })
      line('Hoardings', 'billboard', 9, 14, { every: 210, from: 260, to: 980, seed: 3 })
      line('Desert houses', 'house', 18, 50, { from: 0, to: 300, count: 9, seed: 31 })
      put('Fort gate', 'fort3', 1018, { turn: 0 }, { }); put('Far gate', 'fort3', 1372, { turn: 0 })
      put('Stand', 'stand1', 88, { edge: -9, turn: 90 }); put('Stand 2', 'stand2', 120, { edge: -9, turn: 90 })
      put('Start arch', 'gantry', 110, {})
      const loop = loose(o)
      for (const [d, s] of [[420, 6], [422, 6.4], [424, 6], [700, -6], [702, -6.3], [1500, 6], [1502, 6.3], [1504, 6]]) loop('hay', d, s, 60, d * 11)
      for (const [d, s] of [[560, -6], [563, -5.6], [566, -6], [1080, 5], [1083, 5.4], [1120, -5], [1123, -5.4], [1700, -6], [1703, -5.7]]) loop('barrel2', d, s, 28)
      for (const [d, s] of [[300, 6.4], [303, 6.6], [306, 6.4], [850, 6], [853, 6.3], [856, 6]]) loop('trafficcone', d, s, 4)
    },
  },
  // ---------------------------------------------------------------- the city after rain
  {
    id: 'neon', name: 'Neon Nagar', blurb: 'Rain, reflections and a flyover at midnight', laps: 3, card: ['#3a1d7a', '#c81f78'],
    chai: [[230, 0, 3], [510, -2, 2], [760, 2, 3], [1060, 0, 3], [1380, 0, 2], [1720, 2, 3]], pads: [[320, 2.8], [690, 0], [1010, -2.8], [1500, 2.6], [1850, -2]], ramps: [[1600, 3.4]],
    env: { time: 22.6, azimuth: 200, clouds: 0.55, haze: 1, fog: 0.0085, fogFalloff: 0.035, fogBase: 0, fogColor: '#8f7bff', wind: 0.2, sun: 2.4, ambient: 2.6, exposure: 0.9, saturation: 1.16, contrast: 1.06, bloom: 0.13, vignette: 0.4, shadowDistance: 90 },
    terrain: { style: 'flat', size: 900, height: 0, seed: 1, res: 257, low: 'concrete', slope: 'concrete', path: 'concrete', peak: 'concrete', grass: false, scale: 0.14, tint: '#5a5a66', wet: 0.75 },
    road: {
      width: 14, blend: 24, lean: 5, start: 90, rail: 'neon', surface: 'wet', kerb: '#e0218a', lineColor: '#e8e4ff',
      points: pts([
        [-70, 0, 170], [40, 0, 172], [150, 0, 168], [218, 0, 120], [214, 0, 44], [150, 0, 6], [96, 0, -46], [120, 1, -116], [196, 6, -150, { kind: 'bridge' }], [238, 12, -216], [176, 15, -278], [72, 15, -286], [-24, 13, -262], [-84, 8, -206], [-90, 2, -132, { kind: 'ground' }],
        [-60, 0, -66], [-96, -1, -10, { kind: 'tunnel' }], [-170, -2, 4], [-236, -1, -30], [-296, 0, -10, { kind: 'ground' }], [-306, 0, 66], [-252, 0, 104], [-222, 0, 150], [-160, 0, 172],
      ]),
    },
    objects: (o) => {
      const line = along(o), put = at(o)
      line('Towers', 'tower', 9, 24, { count: 74, seed: 5, keep: 9 })
      o('Far towers', { scatter: { kind: 'tower', count: 90, radius: 420, seed: 8, size: 1.5, keep: 60 } })
      line('Lamps', 'streetlight2', 2.7, 2.7, { every: 38, seed: 2, side: 'left' })
      line('Food stalls', 'shop', 4.2, 5, { count: 16, seed: 9, from: 0, to: 420 })
      line('Hoardings', 'billboard', 5, 7, { every: 130, seed: 4 })
      line('Rickshaws', 'rickshaw', 3.6, 5, { count: 14, seed: 6, face: false })
      line('Fans', 'crowd', 3.3, 4, { every: 15, from: 30, to: 125, side: 'right', solid: false })
      put('Stand', 'stand1', 68, { edge: -9, turn: 90 }); put('Stand 2', 'stand2', 98, { edge: -9, turn: 90 })
      put('Start arch', 'gantry', 90, {})
      const loop = loose(o)
      for (const [d, s] of [[260, 5.5], [263, 5.8], [266, 5.5], [540, -5.5], [543, -5.8], [546, -5.5], [1160, 5.6], [1163, 5.9], [1166, 5.6]]) loop('trafficcone', d, s, 4)
      for (const [d, s] of [[430, -5.6], [432, -5.9], [1250, 5.7], [1252, 5.4], [1254, 5.7]]) loop('barrel3', d, s, 28)
    },
  },
]
