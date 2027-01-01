/** The native engine, seen from the page. It lives in the program around the page and draws there; the page sends what happened
 *  since the last picture, and gets the next picture back: through memory both can see, or else as plain bytes. */
import type { Engine } from './host'
import { ask, pc } from './pc'

interface Frame { s: number; w: number; h: number; m: number; e: unknown[] }
interface View { addEventListener(t: 'sharedbufferreceived', f: (e: { getBuffer(): ArrayBuffer; additionalData: { each: number } }) => void): void }
/** Commands whose answer matters now. All others travel with the next picture. */
const ANSWERS = new Set(['sample', 'object', 'bones', 'place', 'check', 'shader', 'model', 'state', 'names', 'drawn'])

export class NativeEngine implements Engine {
  wantsMouse = false
  private inputs: unknown[][] = []
  private message = 0
  private events: unknown[] = []
  private busy = false
  private due = false
  private since = 0
  private lost = 0
  private memory?: { bytes: Uint8Array; each: number }
  private gl!: WebGL2RenderingContext
  private size = ''
  private picture = ''
  private later = 0

  async start(canvas: HTMLCanvasElement, quality: number) {
    const gl = canvas.getContext('webgl2', { alpha: false, antialias: false, depth: false, powerPreference: 'high-performance', preserveDrawingBuffer: true })
    if (!gl) throw new Error('This computer can\'t show pictures with WebGL. Updating the graphics driver often helps.')
    this.gl = gl
    const p = gl.createProgram()!
    for (const [t, s] of [[gl.VERTEX_SHADER, 'void main(){vec2 p=vec2(gl_VertexID&1,gl_VertexID>>1);at=p*2.;gl_Position=vec4(p*4.-1.,0,1);}'], [gl.FRAGMENT_SHADER, 'uniform sampler2D t;out vec4 c;void main(){c=vec4(texture(t,at).bgr,1);}']] as const) {
      const k = gl.createShader(t)!
      gl.shaderSource(k, '#version 300 es\nprecision highp float;' + (t === gl.VERTEX_SHADER ? 'out' : 'in') + ' vec2 at;' + s)
      gl.compileShader(k)
      gl.attachShader(p, k)
    }
    gl.linkProgram(p)
    gl.useProgram(p)
    gl.bindTexture(gl.TEXTURE_2D, gl.createTexture())
    for (const k of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, k, gl.LINEAR)
    for (const k of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, k, gl.CLAMP_TO_EDGE)
    const view = (globalThis as { chrome?: { webview?: View } }).chrome?.webview
    view?.addEventListener('sharedbufferreceived', (e) => { this.memory = { bytes: new Uint8Array(e.getBuffer()), each: e.additionalData.each } })
    this.now('hello')
    this.inputs.push(['q', quality])
    if (view) void ask('share').catch(() => {})
  }

  // ---- messages: a line of JSON, then bytes
  private head(op: string, more: object = {}) {
    clearTimeout(this.later)
    this.later = 0
    const s = JSON.stringify({ n: this.message++, i: this.inputs, op, ...more }) + '\n'
    this.inputs = []
    return s
  }
  /** Waits for the answer, like a call into the engine. */
  private now(op: string, more?: object, body?: string | Uint8Array, bytes = false): string {
    const x = new XMLHttpRequest(), h = this.head(op, more)
    x.open('POST', 'do', false)
    if (bytes) x.overrideMimeType('text/plain; charset=x-user-defined')
    x.send(typeof body === 'string' || !body ? h + (body ?? '') : new Blob([h, body as BlobPart]))
    if (x.status !== 200) throw new Error('The engine is not answering')
    return x.responseText
  }
  private tell(...i: unknown[]) {
    this.inputs.push(i)
    // without pictures on the way, things are sent a moment later
    if (!this.later) this.later = window.setTimeout(() => { this.later = 0; if (this.inputs.length && !this.busy) void fetch('do', { method: 'POST', body: this.head('') }).catch(() => {}) }, 60)
  }

  command(json: string, name: string) { if (ANSWERS.has(name)) return this.now('command', {}, json); this.tell('c', JSON.parse(json)); return '' }
  load(json: string) { this.now('load', {}, json) }
  play() { this.tell('play') }
  stop() { this.tell('stop') }
  quality(q: number) { this.tell('q', q) }
  api() { return this.now('api') }
  header() { return this.now('header') }
  asset(id: string, type: string, data: Uint8Array) { this.now('asset', { id, type }, data) }
  sample(id: string, mono: Float32Array, rate: number) { this.now('sample', { id, rate }, new Uint8Array(mono.buffer, mono.byteOffset, mono.byteLength)) }
  pointer(...a: [number, number, number, number, number, number, number]) {
    const last = this.inputs.at(-1)
    if (a[0] === 1 && last?.[0] === 'p' && last[1] === 1 && last[2] === a[1]) this.inputs.pop()  // only the latest place counts
    this.tell('p', ...a)
  }
  look(x: number, y: number) { this.tell('l', x, y) }
  wheel(x: number, y: number, zoom: number) { this.tell('w', x, y, zoom) }
  key(name: string, down: number) { this.tell('k', name, down) }
  gamepad(...a: [number, number, number, number]) { this.tell('g', ...a) }
  blur() { this.tell('b') }
  sound(on: boolean) { this.tell('a', on ? 1 : 0) }

  // ---- pictures
  resize(w: number, h: number, dpr: number) {
    const s = `${w},${h},${dpr}`
    if (s === this.size) return
    this.size = s
    this.tell('r', w, h, dpr)
    if (this.picture) this.draw()  // a canvas is empty after its size changed
  }
  private draw() { const c = this.gl.canvas; this.gl.viewport(0, 0, c.width, c.height); this.gl.drawArrays(this.gl.TRIANGLES, 0, 3) }
  private show(f: Frame, bytes: Uint8Array) {
    const { gl } = this, s = `${f.w},${f.h}`
    this.wantsMouse = !!f.m
    this.events.push(...f.e)
    if (s !== this.picture) { this.picture = s; gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, f.w, f.h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null) }
    const { bytes: from, at } = f.s >= 0 ? { bytes: this.memory!.bytes, at: f.s * this.memory!.each } : { bytes, at: 0 }
    gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, f.w, f.h, gl.RGBA, gl.UNSIGNED_BYTE, from, at)
    this.draw()
  }
  private split(b: Uint8Array): [Frame, Uint8Array] { const n = b.indexOf(10); return [JSON.parse(new TextDecoder().decode(n < 0 ? b : b.subarray(0, n))), b.subarray(n + 1)] }
  frame(dt: number) {
    this.since += dt
    if (this.busy) { this.due = true; return }
    void this.next()
  }
  private async next(): Promise<void> {
    this.busy = true
    this.due = false
    const dt = this.since
    this.since = 0
    try {
      const r = await fetch('do', { method: 'POST', body: this.head('frame', { dt, shared: !!this.memory }) })
      if (!r.ok) throw new Error('status ' + r.status)
      this.show(...this.split(new Uint8Array(await r.arrayBuffer())))
      this.lost = 0
    } catch (e) { if (++this.lost === 30) this.events.push({ type: 'log', kind: 'error', text: 'The engine stopped answering. Please start Zino Studio again. Your game is saved.' }); this.due = false }
    this.busy = false
    if (this.due) void this.next()  // the screen was ready for this one a while ago
  }
  /** One picture right now, for photos and thumbnails. */
  still(dt: number) {
    const shared = !!this.memory, t = this.now('frame', { dt, now: true, shared }, '', true), b = new Uint8Array(t.length)
    for (let i = 0; i < t.length; i++) b[i] = t.charCodeAt(i)
    this.show(...this.split(b))
  }
  /** What has arrived; `all` also fetches what the engine still has. */
  take(all: boolean) {
    const e = this.events
    this.events = []
    if (all) { const s = this.now('events'); if (s) e.push(...JSON.parse(s)) }
    return e
  }
  get graphics() { return pc!.renderer }
}
