/** Makes an installable Android app out of the ready-made shell: fills in its manifest, adds the game, and signs it the way
 *  Android asks for ("APK Signature Scheme v2"). Works in the browser and in Node. */
import { deflateSync, unzipSync } from 'fflate'
import { appIdProblem, versionProblem, type AppOptions, type FileSet } from './apps'
import { joined, open, type Shell } from './shells'

const text = new TextEncoder(), data = (b: Uint8Array) => new DataView(b.buffer, b.byteOffset, b.length)
const u32 = (n: number) => new Uint8Array([n & 255, (n >> 8) & 255, (n >> 16) & 255, n >>> 24])
const u64 = (n: number) => joined(u32(n % 2 ** 32), u32(Math.floor(n / 2 ** 32)))

// ---------------------------------------------------------------- the manifest, in Android's binary form
/** Replaces whole texts, and the numbers of attributes that are known by name. */
export function patchManifest(b: Uint8Array, words: Record<string, string>, numbers: Record<string, number>) {
  const v = data(b), pool = 8, size = v.getUint32(pool + 4, true), count = v.getUint32(pool + 8, true), utf8 = !!(v.getUint32(pool + 16, true) & 256), start = pool + v.getUint32(pool + 20, true)
  if (v.getUint16(0, true) !== 3 || v.getUint16(pool, true) !== 1) throw new Error('This is not a manifest')
  const all = Array.from({ length: count }, (_, i) => {
    let at = start + v.getUint32(pool + 28 + i * 4, true)
    if (utf8) {
      at += b[at] & 128 ? 2 : 1  // how many letters, then how many bytes
      const n = b[at] & 128 ? ((b[at] & 127) << 8) | b[at + 1] : b[at]
      at += b[at] & 128 ? 2 : 1
      return new TextDecoder().decode(b.subarray(at, at + n))
    }
    const n = v.getUint16(at, true)
    return String.fromCharCode(...Array.from({ length: n }, (_, k) => v.getUint16(at + 2 + k * 2, true)))
  })
  for (const w of Object.keys(words)) if (!all.includes(w)) throw new Error(`The app shell has no ${w}`)
  const offsets: Uint8Array[] = [], texts: Uint8Array[] = []
  let at = 0
  for (const s of all.map((s) => words[s] ?? s)) {
    const t = new Uint8Array(4 + s.length * 2), w = data(t)
    w.setUint16(0, s.length, true)
    for (let i = 0; i < s.length; i++) w.setUint16(2 + i * 2, s.charCodeAt(i), true)
    offsets.push(u32(at)); texts.push(t); at += t.length
  }
  const body = joined(...texts, new Uint8Array(-at & 3)), rest = b.slice(pool + size), r = data(rest)
  // elements: every attribute is 20 bytes; the name is a number in the list of texts
  for (let p = 0; p < rest.length; p += r.getUint32(p + 4, true))
    if (r.getUint16(p, true) === 0x102) for (let i = 0, n = r.getUint16(p + 28, true); i < n; i++) {
      const a = p + 16 + r.getUint16(p + 24, true) + i * r.getUint16(p + 26, true), k = numbers[all[r.getUint32(a + 4, true)]]
      if (k !== undefined) r.setUint32(a + 16, k, true)
    }
  const head = joined(new Uint8Array([1, 0, 28, 0]), u32(28 + count * 4 + body.length), u32(count), u32(0), u32(0), u32(28 + count * 4), u32(0))
  const out = joined(b.slice(0, 8), head, ...offsets, body, rest)
  data(out).setUint32(4, out.length, true)
  return out
}

// ---------------------------------------------------------------- the zip
const table = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1; return n >>> 0 })
export const crc32 = (b: Uint8Array) => { let c = 0xffffffff; for (let i = 0; i < b.length; i++) c = table[(c ^ b[i]) & 255] ^ (c >>> 8); return ~c >>> 0 }
/** Files that can't get smaller are stored, and those start at a multiple of 4, as Android wants. */
function zipParts(files: FileSet, program = '') {
  const local: Uint8Array[] = [], central: Uint8Array[] = []
  let at = 0
  for (const [path, body] of Object.entries(files)) {
    const stored = /\.(arsc|png|jpe?g|mp3|ogg|webp)$/.test(path), packed = stored ? body : deflateSync(body, { level: 9 }), name = text.encode(path)
    const pad = stored ? -(at + 30 + name.length) & 3 : 0, extra = pad ? new Uint8Array(pad) : new Uint8Array(0)
    const h = new Uint8Array(26), v = data(h)
    v.setUint16(0, 20, true)                 // needs version 2.0
    v.setUint16(2, 0x800, true)              // names are UTF-8
    v.setUint16(4, stored ? 0 : 8, true)
    v.setUint32(6, 0x00210000, true)         // 1 January 1980, so the same game gives the same file
    v.setUint32(10, crc32(body), true)
    v.setUint32(14, packed.length, true)
    v.setUint32(18, body.length, true)
    v.setUint16(22, name.length, true)
    v.setUint16(24, extra.length, true)
    const c = h.slice(); data(c).setUint16(24, 0, true)
    // iPhones and Macs also want to know which file is the program
    const mode = program ? (path === program ? 0o100755 : 0o100644) << 16 >>> 0 : 0
    central.push(joined(u32(0x02014b50), new Uint8Array([20, program ? 3 : 0]), c, new Uint8Array(6), u32(mode), u32(at), name))
    local.push(u32(0x04034b50), h, name, extra, packed)
    at += 30 + name.length + extra.length + packed.length
  }
  return { files: joined(...local), central: joined(...central), count: central.length }
}
const ending = (count: number, size: number, at: number) => joined(u32(0x06054b50), new Uint8Array(4), new Uint8Array([count & 255, count >> 8, count & 255, count >> 8]), u32(size), u32(at), new Uint8Array(2))

export function zipped(files: FileSet, program = '') {
  const z = zipParts(files, program)
  return joined(z.files, z.central, ending(z.count, z.central.length, z.files.length))
}

// ---------------------------------------------------------------- the key
export interface SignKey { key: string; cert: string }  // PKCS#8 and X.509, as base64
const RSA = { name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-256' }
const base64 = (b: Uint8Array) => { let s = ''; for (let i = 0; i < b.length; i += 8192) s += String.fromCharCode(...b.subarray(i, i + 8192)); return btoa(s) }
const unbase64 = (s: string) => Uint8Array.from(atob(s), (c) => c.charCodeAt(0))
const der = (tag: number, ...parts: Uint8Array[]) => {
  const b = joined(...parts), n = b.length
  return joined(new Uint8Array([tag, ...(n < 128 ? [n] : n < 256 ? [0x81, n] : [0x82, n >> 8, n & 255])]), b)
}
const oid = (...b: number[]) => der(6, new Uint8Array(b))
/** A new key with a certificate that names the app. Android only asks that updates carry the same one. */
export async function newKey(name: string): Promise<SignKey> {
  const pair = await crypto.subtle.generateKey({ ...RSA, modulusLength: 2048, publicExponent: new Uint8Array([1, 0, 1]) }, true, ['sign', 'verify'])
  const spki = new Uint8Array(await crypto.subtle.exportKey('spki', pair.publicKey)), pkcs8 = new Uint8Array(await crypto.subtle.exportKey('pkcs8', pair.privateKey))
  const algorithm = der(0x30, oid(0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 1, 1, 0x0b), der(5)), who = der(0x30, der(0x31, der(0x30, oid(0x55, 4, 3), der(0x0c, text.encode(name.slice(0, 60))))))
  const serial = crypto.getRandomValues(new Uint8Array(8))
  serial[0] = (serial[0] & 127) | 64
  const body = der(0x30, der(0xa0, der(2, new Uint8Array([2]))), der(2, serial), algorithm, who, der(0x30, der(0x17, text.encode('250101000000Z')), der(0x18, text.encode('20650101000000Z'))), who, spki)
  const signed = new Uint8Array(await crypto.subtle.sign(RSA, pair.privateKey, body as BufferSource))
  return { key: base64(pkcs8), cert: base64(der(0x30, body, algorithm, der(3, new Uint8Array([0]), signed))) }
}
export const isKey = (k: unknown): k is SignKey => typeof (k as SignKey)?.key === 'string' && typeof (k as SignKey).cert === 'string'
/** The public key inside a certificate: its seventh field, after version, number, algorithm, issuer, dates and name. */
function publicKey(cert: Uint8Array) {
  const field = (at: number) => { let n = cert[at + 1], head = 2; if (n > 128) { const k = n & 127; n = 0; for (let i = 0; i < k; i++) n = n * 256 + cert[at + 2 + i]; head += k } return { inside: at + head, end: at + head + n } }
  let at = field(field(0).inside).inside
  for (let i = 0; i < 6; i++) at = field(at).end
  return cert.slice(at, field(at).end)
}

// ---------------------------------------------------------------- the signature
const sha256 = async (b: Uint8Array) => new Uint8Array(await crypto.subtle.digest('SHA-256', b as BufferSource))
const sized = (b: Uint8Array) => joined(u32(b.length), b)
const SHA256_RSA = 0x0103
/** Android's digest of the whole file: every megabyte on its own, and then all of those together. */
async function digest(parts: Uint8Array[]) {
  const sums: Uint8Array[] = []
  for (const p of parts) for (let i = 0; i < p.length; i += 1 << 20) { const c = p.subarray(i, i + (1 << 20)); sums.push(await sha256(joined(new Uint8Array([0xa5]), u32(c.length), c))) }
  return sha256(joined(new Uint8Array([0x5a]), u32(sums.length), ...sums))
}
export async function signedZip(files: FileSet, key: SignKey) {
  const z = zipParts(files), cert = unbase64(key.cert), secret = await crypto.subtle.importKey('pkcs8', unbase64(key.key), RSA, false, ['sign'])
  // the digest is made as if the signature weren't there: the ending still points at its place
  const sum = await digest([z.files, z.central, ending(z.count, z.central.length, z.files.length)])
  const about = joined(sized(sized(joined(u32(SHA256_RSA), sized(sum)))), sized(sized(cert)), sized(new Uint8Array(0)))
  const mark = new Uint8Array(await crypto.subtle.sign(RSA, secret, about as BufferSource))
  const signer = joined(sized(about), sized(sized(joined(u32(SHA256_RSA), sized(mark)))), sized(publicKey(cert)))
  const v2 = sized(sized(signer)), pair = joined(u64(v2.length + 4), u32(0x7109871a), v2), size = pair.length + 24
  const block = joined(u64(size), pair, u64(size), text.encode('APK Sig Block 42'))
  return joined(z.files, block, z.central, ending(z.count, z.central.length, z.files.length + block.length))
}

/** `game` is a website with index.html at the top; `front` is the icon with 432 pixels. */
export async function androidApp(shell: Shell, game: FileSet, front: Uint8Array, o: AppOptions, key: SignKey) {
  const problem = appIdProblem(o.id) || versionProblem(o.version)
  if (problem) throw new Error(problem)
  const files: FileSet = unzipSync(open(shell)), way = { any: 13, landscape: 6, portrait: 7 }[o.orientation]
  files['AndroidManifest.xml'] = patchManifest(files['AndroidManifest.xml'], { 'app.zino.placeholder': o.id, 'zino.label': o.name, 'zino.version': o.version }, { versionCode: o.build, screenOrientation: way })
  files['res/mipmap-xxxhdpi-v4/icon_front.png'] = front
  for (const [path, body] of Object.entries(game)) files['assets/' + path] = body
  return signedZip(files, key)
}
