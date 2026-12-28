// Turns a detailed car model into one that is quick to load and draw in a race.
//   node games/pack-car.ts <car.glb> games/assets/<name>.glb
// The result faces -Z, has one shared wheel on four "Wheel" nodes, and one part per role:
// Paint (takes the colour of the object), Trim (every solid colour, through a small palette), Glass, Lens, Headlight and Brake.
import { readFileSync, writeFileSync } from 'node:fs';
import { deflateSync } from 'node:zlib';
import { MeshoptSimplifier as S, MeshoptEncoder as E } from 'meshoptimizer';

await S.ready;
await E.ready;
const [from, to] = process.argv.slice(2);
const file = readFileSync(from);
const jsonLen = file.readUInt32LE(12), g = JSON.parse(file.subarray(20, 20 + jsonLen).toString());
const bin = file.subarray(28 + jsonLen);

function floats(i: number) {
  const a = g.accessors[i], v = g.bufferViews[a.bufferView], n = ({ SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 } as any)[a.type], out = new Float32Array(a.count * n);
  const at = (v.byteOffset ?? 0) + (a.byteOffset ?? 0), stride = v.byteStride ?? n * 4;
  for (let k = 0; k < a.count; k++) for (let c = 0; c < n; c++) out[k * n + c] = bin.readFloatLE(at + k * stride + c * 4);
  return out;
}
function ints(i: number) {
  const a = g.accessors[i], v = g.bufferViews[a.bufferView], at = (v.byteOffset ?? 0) + (a.byteOffset ?? 0), out = new Uint32Array(a.count);
  for (let k = 0; k < a.count; k++) out[k] = a.componentType === 5125 ? bin.readUInt32LE(at + k * 4) : bin.readUInt16LE(at + k * 2);
  return out;
}
type M = number[];
const mul = (a: M, b: M) => { const o = Array(16).fill(0); for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) for (let k = 0; k < 4; k++) o[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k]; return o; };
function local(n: any): M {
  if (n.matrix) return n.matrix;
  const [x, y, z, w] = n.rotation ?? [0, 0, 0, 1], [a, b, c] = n.scale ?? [1, 1, 1], [p, q, r] = n.translation ?? [0, 0, 0];
  return [(1 - 2 * (y * y + z * z)) * a, 2 * (x * y + z * w) * a, 2 * (x * z - y * w) * a, 0, 2 * (x * y - z * w) * b, (1 - 2 * (x * x + z * z)) * b, 2 * (y * z + x * w) * b, 0,
    2 * (x * z + y * w) * c, 2 * (y * z - x * w) * c, (1 - 2 * (x * x + y * y)) * c, 0, p, q, r, 1];
}

/** Triangles that end up in one draw call. */
class Part {
  v: number[] = []; i: number[] = []; seen = new Map<string, number>();
  add(pos: Float32Array, nrm: Float32Array, idx: Uint32Array, m: M, u: number, shade: number, keep: number) {
    // each piece is simplified on its own, so a thin badge never loses out to a big door
    const n = pos.length / 3, P = new Float32Array(n * 3), N = new Float32Array(n * 3);
    for (let k = 0; k < n; k++) {
      const [x, y, z] = [pos[k * 3], pos[k * 3 + 1], pos[k * 3 + 2]], [a, b, c] = [nrm[k * 3], nrm[k * 3 + 1], nrm[k * 3 + 2]];
      const w = [m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13], m[2] * x + m[6] * y + m[10] * z + m[14]];
      const q = [m[0] * a + m[4] * b + m[8] * c, m[1] * a + m[5] * b + m[9] * c, m[2] * a + m[6] * b + m[10] * c], l = Math.hypot(...q) || 1;
      P.set([-w[2], w[1], w[0]], k * 3);  // the front turns from -X to -Z
      N.set([-q[2] / l, q[1] / l, q[0] / l], k * 3);
    }
    if (keep < 1) [idx] = S.simplifyWithAttributes(idx, P, 3, N, 3, [0.35, 0.35, 0.35], null, Math.max(36, Math.floor(idx.length / 3 * keep) * 3), 0.02);
    for (const k of idx) {
      const e = [P[k * 3], P[k * 3 + 1], P[k * 3 + 2], N[k * 3], N[k * 3 + 1], N[k * 3 + 2]], id = e.map((f) => f.toFixed(4)).join() + '|' + u + '|' + shade;
      let at = this.seen.get(id);
      if (at === undefined) { at = this.v.length / 8; this.seen.set(id, at); this.v.push(...e, u, shade); }
      this.i.push(at);
    }
  }
  get triangles() { return this.i.length / 3; }
}

const names: string[] = g.materials.map((m: any) => m.name.replace(/^.*\|\s*/, ''));
const parts = new Map<string, Part>(), part = (n: string) => parts.get(n) ?? (parts.set(n, new Part()), parts.get(n)!);
const palette: { color: number[]; metal: number; rough: number }[] = [], slot = new Map<number, number>();
const swatch = (m: number) => {
  if (!slot.has(m)) {
    const p = g.materials[m].pbrMetallicRoughness;
    let color = p.baseColorFactor.slice(0, 3);
    if (names[m] === 'Panel gap') color = [0.006, 0.006, 0.007];  // it was a dark version of the paint
    slot.set(m, palette.push({ color, metal: p.metallicFactor ?? 1, rough: p.roughnessFactor ?? 1 }) - 1);
  }
  return slot.get(m)!;
};
let wheelAt: number[][] = [];
const PAINT = names.find((n) => n === 'Cherry red enamel' || n === 'Metallic sky blue')!;
const fine = PAINT === 'Metallic sky blue';  // this one has three times as many triangles
function visit(i: number, up: M, group: string) {
  const n = g.nodes[i], m = mul(up, local(n)), top = group || n.name;
  if (n.mesh !== undefined)
    for (const p of g.meshes[n.mesh].primitives) {
      const name = names[p.material], wheel = /Wheel/.test(top);
      if (wheel && !/Front L/.test(top)) continue;  // one wheel is enough
      const inside = /Seating|Instruments/.test(top);
      let role = 'Trim', shade = 1, keep = 0.72;
      const many = ints(p.indices).length / 3;
      if (wheel) { role = 'Wheel'; keep = name === 'Tyre compound' ? 0.16 : name === 'Pressed steel' ? 0.45 : 0.25; }
      else if (inside) keep = 0.3;
      else if (name === PAINT) { role = 'Paint'; keep = fine ? 0.42 : 1; }
      else if (name === 'Recessed blue') { role = 'Paint'; shade = 0.4; keep = 0.6; }
      else if (name === 'Indicator glazing') { role = 'Lens'; keep = 0.4; }
      else if (name === 'Red edge') { role = 'Paint'; shade = 0.55; }
      else if (name === 'Solar glass') { role = 'Glass'; keep = fine ? 0.4 : 0.8; }
      else if (name === 'Headlight lens') { role = 'Lens'; if (fine) keep = 0.25; }
      else if (name === 'Lamp reflector' && /Grille/.test(top)) role = 'Headlight';
      else if (name === 'Stop lamp' || name === 'Tail reflector') role = 'Brake';
      else if (name === 'Registration ink') keep = 0.3;
      else if (name === 'Rear demister') keep = 0.3;
      else if (fine && many > 2500) keep = 0.36;
      const own = m.slice();
      if (wheel) { const w = local(g.nodes[tops.find((t) => /Front L/.test(g.nodes[t].name))!]); own[12] -= w[12]; own[13] -= w[13]; own[14] -= w[14]; }
      const flat = role === 'Paint' || role === 'Glass' || role === 'Lens' || role === 'Headlight' || role === 'Brake';
      part(role).add(floats(p.attributes.POSITION), floats(p.attributes.NORMAL), ints(p.indices), own, flat ? -1 : swatch(p.material), shade, keep);
    }
  for (const c of n.children ?? []) visit(c, m, top);
}
const identity = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
const tops: number[] = g.scenes[g.scene ?? 0].nodes;
for (const t of tops) visit(t, identity, '');
for (const w of ['Front L', 'Front R', 'Rear L', 'Rear R']) { const t = g.nodes[tops.find((t) => g.nodes[t].name.includes(w))!].translation; wheelAt.push([-t[2], t[1], t[0]]); }

// ---- a small PNG for the palette
function png(w: number, h: number, rgb: Uint8Array) {
  const crcT = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1; return n >>> 0; });
  const crc = (b: Uint8Array) => { let c = 0xffffffff; for (const x of b) c = crcT[(c ^ x) & 255] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; };
  const chunk = (t: string, d: Uint8Array) => { const o = Buffer.alloc(d.length + 12); o.writeUInt32BE(d.length, 0); o.write(t, 4, 'latin1'); o.set(d, 8); o.writeUInt32BE(crc(o.subarray(4, d.length + 8)), d.length + 8); return o; };
  const head = Buffer.alloc(13); head.writeUInt32BE(w, 0); head.writeUInt32BE(h, 4); head[8] = 8; head[9] = 2;
  const raw = Buffer.alloc((w * 3 + 1) * h);
  for (let y = 0; y < h; y++) raw.set(rgb.subarray(y * w * 3, (y + 1) * w * 3), y * (w * 3 + 1) + 1);
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', head), chunk('IDAT', deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]);
}
const N = 32, W = N * 4, srgb = (c: number) => Math.round(255 * (c <= 0.0031308 ? c * 12.92 : 1.055 * c ** (1 / 2.4) - 0.055));
const colors = new Uint8Array(W * 4 * 3), surface = new Uint8Array(W * 4 * 3);
if (palette.length > N) throw new Error('too many materials');
for (let x = 0; x < W; x++) for (let y = 0; y < 4; y++) { const p = palette[x >> 2]; if (p) { colors.set(p.color.map(srgb), (y * W + x) * 3); surface.set([0, Math.round(p.rough * 255), Math.round(p.metal * 255)], (y * W + x) * 3); } }

// ---- the packed file
const chunks: Buffer[] = [], out: any = { asset: { version: '2.0', generator: 'Zino pack-car' }, extensionsUsed: ['KHR_mesh_quantization', 'KHR_materials_clearcoat'], extensionsRequired: ['KHR_mesh_quantization'], scene: 0, scenes: [{ nodes: [] }], nodes: [], meshes: [], materials: [], accessors: [], bufferViews: [], images: [], textures: [], buffers: [] };
let used = 0;
const view = (b: Buffer, extra = {}) => { const pad = (4 - (used % 4)) % 4; if (pad) { chunks.push(Buffer.alloc(pad)); used += pad; } out.bufferViews.push({ buffer: 0, byteOffset: used, byteLength: b.length, ...extra }); chunks.push(b); used += b.length; return out.bufferViews.length - 1; };
for (const b of [png(W, 4, colors), png(W, 4, surface)]) { out.images.push({ bufferView: view(b), mimeType: 'image/png' }); out.textures.push({ source: out.images.length - 1 }); }
const mat = (name: string, color: number[], metallicFactor: number, roughnessFactor: number, extra: any = {}, coat = 0) =>
  out.materials.push({ name, pbrMetallicRoughness: { baseColorFactor: [...color, 1].slice(0, 4), metallicFactor, roughnessFactor, ...(extra.tex ? { baseColorTexture: { index: 0 }, metallicRoughnessTexture: { index: 1 } } : {}) }, doubleSided: true, ...(extra.blend ? { alphaMode: 'BLEND' } : {}), ...(coat ? { extensions: { KHR_materials_clearcoat: { clearcoatFactor: coat, clearcoatRoughnessFactor: 0.04 } } } : {}) }) - 1;
const looks: Record<string, number> = {
  Paint: mat('Paint', g.materials[names.indexOf(PAINT)].pbrMetallicRoughness.baseColorFactor.slice(0, 3), 0.25, 0.3, {}, 1),
  Trim: mat('Trim', [1, 1, 1], 1, 1, { tex: 1 }),
  Glass: mat('Glass', [0.03, 0.05, 0.06, 0.42], 0, 0.05, { blend: 1 }),
  Lens: mat('Lens', [0.75, 0.82, 0.85, 0.16], 0, 0.08, { blend: 1 }),
  Headlight: mat('Headlight', [0.72, 0.71, 0.67], 0.9, 0.2),
  Brake: mat('Brake', [0.42, 0.004, 0.01], 0.05, 0.18, {}, 1),
};
looks.Wheel = looks.Trim;
function mesh(name: string) {
  const p = part(name), n = p.v.length / 8;
  const [order] = E.reorderMesh(new Uint32Array(p.i), true, true), idx = new Uint32Array(p.i.length);
  for (let k = 0; k < idx.length; k++) idx[k] = order[p.i[k]];
  let r = 0;
  for (let k = 0; k < n; k++) for (let c = 0; c < 3; c++) r = Math.max(r, Math.abs(p.v[k * 8 + c]));
  const pos = Buffer.alloc(n * 8), nrm = Buffer.alloc(n * 4), uv = Buffer.alloc(n * 4), lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
  const textured = p.v[6] >= 0;
  for (let k = 0; k < n; k++) {
    const at = order[k];
    for (let c = 0; c < 3; c++) { const q = Math.round(p.v[k * 8 + c] / r * 32767); pos.writeInt16LE(q, at * 8 + c * 2); lo[c] = Math.min(lo[c], q); hi[c] = Math.max(hi[c], q); nrm.writeInt8(Math.round(p.v[k * 8 + 3 + c] * 127), at * 4 + c); }
    if (textured) { uv.writeUInt16LE(Math.round((p.v[k * 8 + 6] + 0.5) / N * 65535), at * 4); uv.writeUInt16LE(32768, at * 4 + 2); }
    else { const s = Math.round(p.v[k * 8 + 7] * 255); uv.set([s, s, s, 255], at * 4); }
  }
  const acc = (bufferView: number, componentType: number, count: number, type: string, extra = {}) => out.accessors.push({ bufferView, componentType, count, type, ...extra }) - 1;
  const small = n < 65536, ib = Buffer.alloc(idx.length * (small ? 2 : 4));
  idx.forEach((x, k) => small ? ib.writeUInt16LE(x, k * 2) : ib.writeUInt32LE(x, k * 4));
  const attributes: any = { POSITION: acc(view(pos, { byteStride: 8 }), 5122, n, 'VEC3', { normalized: true, min: lo, max: hi }), NORMAL: acc(view(nrm, { byteStride: 4 }), 5120, n, 'VEC3', { normalized: true }) };
  if (textured) attributes.TEXCOORD_0 = acc(view(uv, { byteStride: 4 }), 5123, n, 'VEC2', { normalized: true });
  else if (name === 'Paint') attributes.COLOR_0 = acc(view(uv, { byteStride: 4 }), 5121, n, 'VEC4', { normalized: true });
  out.meshes.push({ name, primitives: [{ attributes, indices: acc(view(ib), small ? 5123 : 5125, idx.length, 'SCALAR'), material: looks[name] }] });
  console.log(name.padEnd(10), String(p.triangles).padStart(7), 'triangles', String(n).padStart(7), 'points');
  return { mesh: out.meshes.length - 1, scale: [r, r, r] };
}
const node = (n: any) => { out.nodes.push(n); out.scenes[0].nodes.push(out.nodes.length - 1); };
for (const n of ['Paint', 'Trim', 'Headlight', 'Brake', 'Glass', 'Lens']) node({ name: n, ...mesh(n) });
const wheel = mesh('Wheel');
wheelAt.forEach((t, i) => node({ name: 'Wheel ' + ['front left', 'front right', 'rear left', 'rear right'][i], translation: t, ...(i % 2 ? { rotation: [0, 1, 0, 0] } : {}), ...wheel }));
let buffer = Buffer.concat(chunks);
buffer = Buffer.concat([buffer, Buffer.alloc((4 - (buffer.length % 4)) % 4)]);
out.buffers.push({ byteLength: buffer.length });
let text = Buffer.from(JSON.stringify(out));
text = Buffer.concat([text, Buffer.alloc((4 - (text.length % 4)) % 4, ' ')]);
const head = Buffer.alloc(20), mid = Buffer.alloc(8);
head.writeUInt32LE(0x46546c67, 0); head.writeUInt32LE(2, 4); head.writeUInt32LE(28 + text.length + buffer.length, 8); head.writeUInt32LE(text.length, 12); head.writeUInt32LE(0x4e4f534a, 16);
mid.writeUInt32LE(buffer.length, 0); mid.writeUInt32LE(0x004e4942, 4);
writeFileSync(to, Buffer.concat([head, text, mid, buffer]));
console.log(to, ((28 + text.length + buffer.length) / 1024).toFixed(0), 'KB', wheelAt);
