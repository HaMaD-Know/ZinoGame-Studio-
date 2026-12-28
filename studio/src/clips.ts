/** Ready-made animations. Position is in metres and direction in degrees, both from where the object stands. */
import type { Clip, ClipKey, ClipTrack, V3 } from './types'

type Pose = V3 | number | string
/** k([0, a], [0.5, b, 'out']): keys as [time, value, how it moves on]. */
const k = (...l: [number, Pose, string?][]): ClipKey[] => l.map(([t, v, ease]) => ({ t, v, ...(ease && { ease }) }))
const me = (prop: ClipTrack['prop'], ...l: [number, Pose, string?][]): ClipTrack => ({ prop, keys: k(...l) })
const limb = (bone: string, ...l: [number, V3, string?][]): ClipTrack => ({ bone, prop: 'rot', keys: k(...l) })
const body = (...l: [number, V3, string?][]): ClipTrack => ({ bone: 'Body', prop: 'pos', keys: k(...l) })

export const EASES: [string, string][] = [['smooth', 'Smooth'], ['linear', 'Even'], ['in', 'Speeds up'], ['out', 'Slows down'], ['bounce', 'Bounces'], ['spring', 'Springy'], ['flow', 'Flowing'], ['hold', 'Jumps']]
export const READY: Clip[] = [
  { name: 'Spin', length: 3, loop: true, tracks: [me('rot', [0, [0, 0, 0], 'linear'], [3, [0, 360, 0]])] },
  { name: 'Float', length: 3, loop: true, tracks: [me('pos', [0, [0, 0, 0]], [1.5, [0, 0.5, 0]], [3, [0, 0, 0]])] },
  { name: 'Pulse', length: 1, loop: true, tracks: [me('scale', [0, [1, 1, 1]], [0.5, [1.15, 1.15, 1.15]], [1, [1, 1, 1]])] },
  { name: 'Swing', length: 2, loop: true, tracks: [me('rot', [0, [0, 0, -20]], [1, [0, 0, 20]], [2, [0, 0, -20]])] },
  { name: 'Bounce', length: 1, loop: true, tracks: [me('pos', [0, [0, 0, 0], 'out'], [0.4, [0, 1, 0], 'in'], [0.8, [0, 0, 0]]), me('scale', [0, [1, 1, 1]], [0.8, [1, 1, 1], 'out'], [0.88, [1.15, 0.8, 1.15]], [1, [1, 1, 1]])] },
  { name: 'Shake', length: 0.5, tracks: [me('pos', [0, [0, 0, 0]], [0.08, [0.12, 0, 0]], [0.16, [-0.12, 0, 0]], [0.24, [0.08, 0, 0]], [0.32, [-0.08, 0, 0]], [0.42, [0.03, 0, 0]], [0.5, [0, 0, 0]])] },
  { name: 'Pop in', length: 0.8, tracks: [me('scale', [0, [0, 0, 0], 'spring'], [0.8, [1, 1, 1]])] },
  { name: 'Open', length: 1, tracks: [me('rot', [0, [0, 0, 0]], [1, [0, -100, 0]])] },
  { name: 'Close', length: 1, tracks: [me('rot', [0, [0, -100, 0]], [1, [0, 0, 0]])] },
  { name: 'Blink', length: 1, loop: true, tracks: [me('glow', [0, 0], [0.5, 5], [1, 0])] },
]
export const READY_BOT: Clip[] = [
  { name: 'Punch', length: 0.6, tracks: [
    limb('Right arm', [0, [0, 0, 8], 'out'], [0.16, [-50, 0, 14], 'in'], [0.28, [88, 0, 0], 'out'], [0.6, [0, 0, 8]]), limb('Right elbow', [0, [10, 0, 0]], [0.16, [120, 0, 0], 'in'], [0.28, [2, 0, 0]], [0.6, [10, 0, 0]]),
    limb('Left arm', [0, [0, 0, -8]], [0.28, [35, 0, -12]], [0.6, [0, 0, -8]]), limb('Left elbow', [0, [10, 0, 0]], [0.28, [100, 0, 0]], [0.6, [10, 0, 0]]),
    limb('Chest', [0, [0, 0, 0]], [0.16, [0, -28, 0], 'in'], [0.28, [-8, 32, 0], 'out'], [0.6, [0, 0, 0]])] },
  { name: 'Bow', length: 2, tracks: [
    limb('Chest', [0, [0, 0, 0]], [0.6, [-62, 0, 0]], [1.3, [-62, 0, 0]], [2, [0, 0, 0]]), limb('Head', [0, [0, 0, 0]], [0.6, [-22, 0, 0]], [1.3, [-22, 0, 0]], [2, [0, 0, 0]]),
    limb('Right arm', [0, [0, 0, 6]], [0.6, [55, 0, -28]], [1.3, [55, 0, -28]], [2, [0, 0, 6]]), limb('Right elbow', [0, [8, 0, 0]], [0.6, [95, 0, 0]], [1.3, [95, 0, 0]], [2, [8, 0, 0]])] },
  { name: 'Look around', length: 4, loop: true, tracks: [limb('Head', [0, [0, 0, 0]], [0.6, [4, 55, 0]], [1.4, [4, 55, 0]], [2.2, [-4, -55, 0]], [3.2, [-4, -55, 0]], [4, [0, 0, 0]]), limb('Chest', [0, [0, 0, 0]], [0.8, [0, 14, 0]], [1.4, [0, 14, 0]], [2.4, [0, -14, 0]], [3.2, [0, -14, 0]], [4, [0, 0, 0]])] },
  { name: 'Jumping jack', length: 0.8, loop: true, tracks: [
    body([0, [0, 0, 0], 'out'], [0.4, [0, 0.12, 0], 'in'], [0.8, [0, 0, 0]]),
    limb('Left arm', [0, [0, 0, -8]], [0.4, [0, 0, -165]], [0.8, [0, 0, -8]]), limb('Right arm', [0, [0, 0, 8]], [0.4, [0, 0, 165]], [0.8, [0, 0, 8]]),
    limb('Left leg', [0, [0, 0, 0]], [0.4, [0, 0, -28]], [0.8, [0, 0, 0]]), limb('Right leg', [0, [0, 0, 0]], [0.4, [0, 0, 28]], [0.8, [0, 0, 0]])] },
  { name: 'Flip', length: 0.9, tracks: [
    body([0, [0, 0, 0]], [0.12, [0, -0.12, 0], 'out'], [0.45, [0, 1.1, 0], 'in'], [0.78, [0, -0.1, 0]], [0.9, [0, 0, 0]]), limb('Body', [0, [0, 0, 0]], [0.12, [0, 0, 0], 'linear'], [0.78, [360, 0, 0]], [0.9, [360, 0, 0]]),
    ...['Left', 'Right'].flatMap((s) => [limb(s + ' leg', [0, [0, 0, 0]], [0.12, [45, 0, 0]], [0.4, [100, 0, 0]], [0.75, [30, 0, 0]], [0.9, [0, 0, 0]]), limb(s + ' knee', [0, [0, 0, 0]], [0.12, [-80, 0, 0]], [0.4, [-120, 0, 0]], [0.75, [-50, 0, 0]], [0.9, [0, 0, 0]]), limb(s + ' arm', [0, [0, 0, 0]], [0.12, [-40, 0, 0]], [0.35, [110, 0, 0]], [0.9, [0, 0, 0]])])] },
  { name: 'Point', length: 1.6, tracks: [limb('Right arm', [0, [0, 0, 6], 'out'], [0.25, [88, 0, 4]], [1.3, [88, 0, 4]], [1.6, [0, 0, 6]]), limb('Right elbow', [0, [8, 0, 0]], [0.25, [0, 0, 0]], [1.3, [0, 0, 0]], [1.6, [8, 0, 0]]), limb('Head', [0, [0, 0, 0]], [0.3, [0, -6, 0]], [1.3, [0, -6, 0]], [1.6, [0, 0, 0]])] },
]
