/** What the inspector shows for each part of an object. Defaults match the engine's, so untouched fields stay out of the file. */
export type Field =
  | { k: string; label: string; t: 'num'; d: number; min?: number; max?: number; step?: number; unit?: string; slider?: boolean; tip?: string }
  | { k: string; label: string; t: 'bool'; d: boolean; tip?: string }
  | { k: string; label: string; t: 'color'; d: string; tip?: string }
  | { k: string; label: string; t: 'text'; d: string; long?: boolean; tip?: string }
  | { k: string; label: string; t: 'pick'; d: string; of: [string, string][] | string; tip?: string }

const n = (k: string, label: string, d: number, min: number, max: number, step = 0.01, more: object = {}): Field => ({ k, label, t: 'num', d, min, max, step, slider: true, ...more })
const f = (k: string, label: string, d: number, step = 0.1, more: object = {}): Field => ({ k, label, t: 'num', d, step, ...more })
const y = (k: string, label: string, d: boolean, tip?: string): Field => ({ k, label, t: 'bool', d, tip })
const c = (k: string, label: string, d: string): Field => ({ k, label, t: 'color', d })
const p = (k: string, label: string, d: string, of: string | [string, string][], tip?: string): Field => ({ k, label, t: 'pick', d, of, tip })

export const LOOK: Field[] = [
  c('color', 'Colour', '#e7e7e7'), p('pattern', 'Material', 'none', 'pattern'),
  n('metallic', 'Metal', 0, 0, 1), n('roughness', 'Roughness', 0.5, 0, 1), n('glow', 'Glow', 0, 0, 20, 0.1), c('emissive', 'Glow colour', ''), n('opacity', 'Opacity', 1, 0, 1),
  n('scale', 'Pattern size', 0.5, 0.05, 4), n('bump', 'Bumps', 1, 0, 3),
  p('shading', 'Finish', 'standard', [['standard', 'Normal'], ['clearcoat', 'Lacquered'], ['toon', 'Cartoon']]),
  y('glass', 'Glass', false), y('doubleSided', 'Show both sides', false), p('texture', 'Picture', '', 'image'), p('shader', 'Custom shader', '', 'shader'),
]
export const PARTS: { key: string; name: string; icon: string; tip: string; fields: Field[] }[] = [
  {
    key: 'body', name: 'Physics', icon: 'physics', tip: 'Things can bump into it, and it can fall', fields: [
      p('type', 'Type', 'static', [['static', 'Stays put'], ['dynamic', 'Falls and rolls'], ['kinematic', 'Moved by scripts']]),
      y('sensor', 'Walk through', false, 'Only notices touches'), f('mass', 'Weight', 0, 1, { min: 0, unit: 'kg', tip: '0 works it out from the size' }), n('bounce', 'Bounce', 0.1, 0, 1), n('friction', 'Friction', 0.6, 0, 2), n('gravity', 'Gravity', 1, -1, 3), n('drag', 'Air drag', 0.05, 0, 3),
      p('shape', 'Hit shape', 'auto', [['auto', 'Automatic'], ['box', 'Box'], ['sphere', 'Ball'], ['capsule', 'Capsule'], ['cylinder', 'Cylinder'], ['convex', 'Shrink-wrap'], ['mesh', 'Exact (static only)']]), y('lockRotation', 'Never tip over', false), y('flat', 'Stay in one plane', false, 'For 2D-style games'), y('fast', 'Fast object', false, 'Checks more often, so bullets do not pass through walls'),
    ],
  },
  {
    key: 'player', name: 'Player', icon: 'bot', tip: 'You control it', fields: [
      p('view', 'Camera', 'third', [['third', 'Behind'], ['first', 'Through its eyes'], ['top', 'From above'], ['side', 'From the side'], ['none', 'Not controlled by you']]),
      n('speed', 'Walking speed', 5, 0, 20, 0.1), n('run', 'Running speed', 8, 0, 30, 0.1), n('jump', 'Jump height', 1.6, 0, 10, 0.1), f('jumps', 'Jumps in a row', 1, 1, { min: 0, max: 5 }), n('distance', 'Camera distance', 6, 1, 30, 0.1), n('height', 'Camera height', 1.5, 0, 6, 0.1),
    ],
  },
  { key: 'car', name: 'Car', icon: 'car', tip: 'Four wheels, suspension and an engine', fields: [y('drivable', 'You drive it', true), n('power', 'Engine power', 650, 50, 2000, 10), n('grip', 'Grip', 1.6, 0.2, 4), n('steer', 'Steering angle', 32, 5, 50, 1), n('distance', 'Camera distance', 7, 3, 20, 0.1)] },
  { key: 'light', name: 'Light', icon: 'light', tip: 'Lights up things near it', fields: [p('type', 'Type', 'point', [['point', 'Lamp'], ['spot', 'Spotlight']]), c('color', 'Colour', '#ffffff'), n('intensity', 'Brightness', 20, 0, 400, 1), n('range', 'Reach', 10, 1, 80, 0.5), n('inner', 'Bright cone', 20, 1, 80, 1), n('outer', 'Soft cone', 35, 2, 85, 1), y('shadow', 'Casts shadows', true)] },
  { key: 'particles', name: 'Particles', icon: 'spark', tip: 'Fire, smoke, snow and more', fields: [p('preset', 'Effect', 'fire', 'particles'), y('on', 'On', true), n('rate', 'Amount', 1, 0, 6), n('size', 'Size', 1, 0.1, 5), n('spread', 'Area', 1, 0.1, 6), n('speed', 'Speed', 1, 0.1, 4), c('color', 'Tint', '')] },
  { key: 'sound', name: 'Sound', icon: 'sound', tip: 'Heard when you are close', fields: [p('name', 'Sound', 'coin', 'sound'), n('volume', 'Volume', 1, 0, 2), n('pitch', 'Pitch', 1, 0.25, 4), n('range', 'Reach', 25, 1, 200, 1), y('autoplay', 'Starts by itself', true), y('loop', 'Repeats', true)] },
  { key: 'text', name: 'Text', icon: 'text', tip: 'Words in the world', fields: [{ k: 'text', label: 'Words', t: 'text', d: 'Hello!', long: true }, n('size', 'Size', 0.4, 0.05, 5), c('color', 'Colour', '#ffffff'), y('fixed', 'Keep its direction', false, 'Off: always turns to the camera')] },
  { key: 'water', name: 'Water', icon: 'water', tip: 'Things float on it', fields: [c('color', 'Colour', '#59aabc'), n('height', 'Wave height', 0.3, 0, 3), n('length', 'Wave length', 14, 1, 60, 0.5), n('speed', 'Wave speed', 1, 0, 4), n('clarity', 'Clearness', 6, 0.3, 30, 0.1)] },
  {
    key: 'terrain', name: 'Ground', icon: 'hills', tip: 'A landscape you can sculpt', fields: [
      p('style', 'Style', 'hills', [['flat', 'Flat'], ['hills', 'Hills'], ['mountains', 'Mountains'], ['island', 'Island'], ['canyon', 'Canyon'], ['dunes', 'Dunes']]), f('size', 'Size', 160, 10, { min: 10, max: 1000 }), n('height', 'Height', 14, 0, 120, 0.5), n('detail', 'Detail', 1, 0, 3), f('seed', 'Variation', 1, 1), n('flat', 'Flat middle', 0, 0, 80, 1),
      p('low', 'On flat parts', 'grass', 'pattern'), p('slope', 'On slopes', 'rock', 'pattern'), p('path', 'Paths and beach', 'sand', 'pattern'), p('peak', 'On peaks', 'snow', 'pattern'), f('snow', 'Peaks start at', 1000, 1), f('shore', 'Beach ends at', -1000, 0.1), n('slopeLimit', 'Slope limit', 0.3, 0, 1),
      y('grass', 'Tall grass', true), n('grassHeight', 'Grass height', 0.42, 0.05, 2), n('grassDensity', 'Grass amount', 1, 0, 2), c('grassA', 'Grass, dark', '#66823c'), c('grassB', 'Grass, light', '#9cac61'),
    ],
  },
  { key: 'scatter', name: 'Scatter', icon: 'tree', tip: 'Spreads many copies over the ground', fields: [p('kind', 'What', 'trees', [['trees', 'Trees'], ['pines', 'Pines'], ['palms', 'Palms'], ['forest', 'Mixed forest'], ['bushes', 'Bushes'], ['rocks', 'Rocks'], ['flowers', 'Flowers'], ['mushrooms', 'Mushrooms'], ['crystals', 'Crystals']]), f('count', 'How many', 60, 5, { min: 0, max: 5000 }), n('radius', 'Area', 40, 2, 400, 1), n('size', 'Size', 1, 0.2, 5), n('clear', 'Empty middle', 0, 0, 100, 0.5), f('seed', 'Variation', 1, 1), n('slope', 'Steepest slope', 0.35, 0, 1), f('minHeight', 'Not below', -1000, 0.5), y('solid', 'Solid', true), c('color', 'Tint', '#ffffff')] },
  { key: 'camera', name: 'Camera', icon: 'camera', tip: 'Used while playing', fields: [n('fov', 'Angle of view', 60, 10, 120, 1), { k: 'target', label: 'Follow object', t: 'pick', d: '', of: 'object' }, f('distance', 'Distance', 0, 0.5), f('height', 'Height', 0, 0.5)] },
]
export const WORLD: { name: string; fields: Field[] }[] = [
  { name: 'Sky', fields: [n('time', 'Time of day', 10.5, 0, 24, 0.05), n('azimuth', 'Sun direction', 35, 0, 360, 1), n('sun', 'Sun strength', 1, 0, 4), n('ambient', 'Sky light', 1, 0, 3), n('haze', 'Haze', 1, 0, 8), n('clouds', 'Clouds', 0.45, 0, 1), n('cloudDensity', 'Cloud thickness', 1, 0, 3)] },
  { name: 'Air', fields: [n('fog', 'Fog', 0.004, 0, 0.1, 0.001), c('fogColor', 'Fog colour', '#ffffff'), n('fogFalloff', 'Fog stays low', 0.06, 0, 0.5, 0.005), f('fogBase', 'Fog level', 0, 0.5), n('shafts', 'Light beams', 1, 0, 3), n('wind', 'Wind', 0.35, 0, 3), n('windDir', 'Wind direction', 30, 0, 360, 1)] },
  { name: 'Physics', fields: [n('gravity', 'Gravity', 20, -5, 50, 0.5)] },
  {
    name: 'Picture', fields: [
      y('rays', 'Ray tracing', false),
      n('exposure', 'Brightness', 0, -3, 3), { k: 'tone', label: 'Film look', t: 'pick', d: '0', of: [['0', 'Rich'], ['1', 'Soft']] }, n('contrast', 'Contrast', 1.05, 0.5, 1.6), n('saturation', 'Colourfulness', 1.05, 0, 2), n('warmth', 'Warmth', 0, -1, 1), n('bloom', 'Glow around lights', 0.07, 0, 0.5), n('vignette', 'Dark corners', 0.35, 0, 1), n('grain', 'Film grain', 0.15, 0, 1), n('sharpen', 'Sharpness', 0.5, 0, 1), n('aberration', 'Lens colour fringes', 0, 0, 1),
      n('dof', 'Background blur', 0, 0, 1), n('focus', 'Focus distance', 10, 0.5, 100, 0.5), n('motionBlur', 'Motion blur', 0, 0, 1), n('softness', 'Shadow softness', 0.6, 0, 3), n('shadowDistance', 'Shadow distance', 110, 20, 400, 5),
    ],
  },
]
