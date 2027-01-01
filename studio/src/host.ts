/** Runs the WebAssembly engine on a canvas: clock, input, sound. Shared by the Studio and by exported games. */
interface Module {
  HEAPU8: Uint8Array
  HEAPF32: Float32Array
  UTF8ToString(p: number): string
  stringToNewUTF8(s: string): number
  _malloc(n: number): number
  _free(p: number): void
  [fn: `_zino_${string}`]: (...a: number[]) => number
}
type Factory = (o: object) => Promise<Module>
export type EngineEvent = { type: string } & Record<string, any>

const KEYS: Record<string, string> = {
  ' ': 'space', Enter: 'enter', Escape: 'escape', Tab: 'tab', ArrowLeft: 'left', ArrowRight: 'right', ArrowUp: 'up', ArrowDown: 'down',
  Shift: 'shift', Control: 'ctrl', Alt: 'alt',
}
/** Letters and digits come from the physical key, so WASD stays in place on every keyboard layout. */
export function keyName(e: KeyboardEvent): string {
  if (KEYS[e.key]) return KEYS[e.key]
  const m = /^(?:Key|Digit|Numpad)([A-Z0-9])$/.exec(e.code)
  return m ? m[1].toLowerCase() : e.key.length === 1 ? e.key.toLowerCase() : ''
}

/** What the page needs from an engine. It runs in the page as WebAssembly, or natively in the program around it (native.ts). */
export interface Engine {
  start(canvas: HTMLCanvasElement, quality: number): Promise<void>
  command(json: string, name: string): string
  load(json: string): void
  play(): void
  stop(): void
  quality(q: number): void
  api(): string
  header(): string
  asset(id: string, type: string, data: Uint8Array): void
  sample(name: string, mono: Float32Array, rate: number): void
  resize(w: number, h: number, dpr: number): void
  /** The next picture, for the screen. */
  frame(dt: number): void
  /** A picture that the page can read from the canvas in the same task. */
  still(dt: number): void
  take(all: boolean): unknown[]
  pointer(type: number, id: number, x: number, y: number, button: number, touch: number, add: number): void
  look(x: number, y: number): void
  wheel(x: number, y: number, zoom: number): void
  key(name: string, down: number): void
  gamepad(lx: number, ly: number, rx: number, ry: number): void
  blur(): void
  sound(on: boolean): void
  readonly wantsMouse: boolean
}

class WebEngine implements Engine {
  private m!: Module
  private audio?: AudioContext
  async start(canvas: HTMLCanvasElement, quality: number) {
    const make = (globalThis as unknown as { createZino?: Factory }).createZino
    if (!make) throw new Error('The engine file did not load. Check the connection and reload the page.')
    this.m = await make({ locateFile: (f: string) => 'engine/' + f, print: (t: string) => console.log(t), printErr: (t: string) => console.warn(t) })
    const r = this.str('_zino_init', '#' + canvas.id, quality)
    if (r) throw new Error(r === 3 ? 'The graphics driver could not start the engine: ' + ((this.take(true)[0] as EngineEvent | undefined)?.text ?? 'unknown error') : 'This browser has no WebGL 2 with float textures, which the engine needs.')
  }
  /** Calls an engine function whose first argument is a string. */
  private str(fn: `_zino_${string}`, s: string, ...rest: number[]): number {
    const p = this.m.stringToNewUTF8(s)
    try { return this.m[fn](p, ...rest) } finally { this.m._free(p) }
  }
  command(json: string) { return this.m.UTF8ToString(this.str('_zino_command', json)) }
  load(json: string) { this.str('_zino_load', json) }
  play() { this.m._zino_play() }
  stop() { this.m._zino_stop() }
  quality(q: number) { this.m._zino_quality(q) }
  api() { return this.m.UTF8ToString(this.m._zino_api()) }
  header() { return this.m.UTF8ToString(this.m._zino_header()) }
  asset(id: string, type: string, data: Uint8Array) {
    const p = this.m._malloc(data.length || 1), a = this.m.stringToNewUTF8(id), b = this.m.stringToNewUTF8(type)
    this.m.HEAPU8.set(data, p)
    this.m._zino_asset(a, b, p, data.length)
    for (const q of [p, a, b]) this.m._free(q)
  }
  sample(name: string, mono: Float32Array, rate: number) {
    const p = this.m._malloc(mono.length * 4)
    this.m.HEAPF32.set(mono, p >> 2)
    this.str('_zino_sample', name, p, mono.length, rate)
    this.m._free(p)
  }
  resize(w: number, h: number, dpr: number) { this.m._zino_resize(w, h, dpr) }
  frame(dt: number) { this.m._zino_frame(dt) }
  still(dt: number) { this.m._zino_frame(dt) }
  take(_all: boolean) { const s = this.m.UTF8ToString(this.m._zino_events()); return s ? JSON.parse(s) : [] }
  pointer(...a: [number, number, number, number, number, number, number]) { this.m._zino_pointer(...a) }
  look(x: number, y: number) { this.m._zino_look(x, y) }
  wheel(x: number, y: number, zoom: number) { this.m._zino_wheel(x, y, zoom) }
  key(name: string, down: number) { this.str('_zino_key', name, down) }
  gamepad(...a: [number, number, number, number]) { this.m._zino_gamepad(...a) }
  blur() { this.m._zino_blur() }
  get wantsMouse() { return !!this.m._zino_wants_mouse() }
  sound(on: boolean) {
    if (!on) return void this.audio?.suspend()
    if (!this.audio) {
      const Ctx = window.AudioContext ?? (window as unknown as { webkitAudioContext: typeof AudioContext }).webkitAudioContext
      if (!Ctx) return
      this.audio = new Ctx({ sampleRate: 48000 })
      const n = 2048, node = this.audio.createScriptProcessor(n, 0, 2), p = this.m._malloc(n * 8)
      node.onaudioprocess = (e) => {
        this.m._zino_audio(p, n)
        const L = e.outputBuffer.getChannelData(0), R = e.outputBuffer.getChannelData(1), H = this.m.HEAPF32, o = p >> 2
        for (let i = 0; i < n; i++) { L[i] = H[o + i * 2]; R[i] = H[o + i * 2 + 1] }
      }
      node.connect(this.audio.destination)
    }
    if (this.audio.state !== 'running') void this.audio.resume().catch(() => {})
  }
}

export class Host {
  playing = false
  onEvents: (e: EngineEvent[]) => void = () => {}
  /** Set to false to let the page keep the keyboard, for example while typing. */
  keyboard: (e: KeyboardEvent) => boolean = () => true
  onFrame: (dt: number) => void = () => {}
  running = true
  private last = 0
  private held = new Set<string>()
  private pads: boolean[] = []
  private constructor(private e: Engine, readonly canvas: HTMLCanvasElement) {}

  /** `quality` 0 low to 3 ultra. Throws with a readable message when the device can't run the engine. */
  static async create(canvas: HTMLCanvasElement, quality: number, engine: Engine = new WebEngine()): Promise<Host> {
    const h = new Host(engine, canvas)
    if (!canvas.id) canvas.id = 'zino-view'
    h.fit(false)  // the canvas needs its size before the engine takes it over
    await engine.start(canvas, quality)
    h.fit()
    if (matchMedia('(pointer: coarse)').matches) h.command('options', { touch: true })
    h.listen()
    requestAnimationFrame(h.tick)
    return h
  }

  command<T = unknown>(cmd: string, args: object = {}): T | undefined {
    const out = this.e.command(JSON.stringify({ cmd, ...args }), cmd)
    return out ? (JSON.parse(out) as T) : undefined
  }
  load(project: object) { this.e.load(JSON.stringify(project)) }
  play() { this.e.play(); this.playing = true; this.resumeAudio() }
  stop() { this.e.stop(); this.playing = false; if (document.pointerLockElement) { this.letGo = true; document.exitPointerLock() } }
  /** The mouse was let go by the game, not with the Escape key. */
  private letGo = false
  private freed = 0
  quality(q: number) { this.e.quality(q) }
  api(): string { return this.e.api() }
  header(): string { return this.e.header() }
  addAsset(id: string, type: string, data: Uint8Array) { this.e.asset(id, type, data) }
  /** Decodes any audio file the browser can read and hands the samples to the mixer. */
  async addSound(name: string, data: ArrayBuffer) {
    const ctx = new OfflineAudioContext(1, 1, 44100)
    const buf = await ctx.decodeAudioData(data)
    const mono = new Float32Array(buf.length)
    for (let c = 0; c < buf.numberOfChannels; c++) { const d = buf.getChannelData(c); for (let i = 0; i < d.length; i++) mono[i] += d[i] / buf.numberOfChannels }
    this.e.sample(name, mono, buf.sampleRate)
  }
  events(): EngineEvent[] { return this.e.take(true) as EngineEvent[] }
  /** Draws one picture that can be read from the canvas until this task ends. */
  still(dt = 0.0005) { this.e.still(dt) }

  private heard = false
  /** Browsers only start sound after a click or tap, so every press calls this. */
  resumeAudio() { this.heard = true; this.e.sound(true) }

  private dpr = 1
  private edges = ''
  /** Points at the top that belong to buttons of the page. */
  covered = 0
  fit(tell = true) {
    const r = this.canvas.getBoundingClientRect()
    let d = Math.min(devicePixelRatio || 1, 2)
    d = Math.min(d, Math.sqrt(3.2e6 / Math.max(1, r.width * r.height)))
    const w = Math.max(16, Math.round(r.width * d)), h = Math.max(16, Math.round(r.height * d))
    if (this.canvas.width !== w || this.canvas.height !== h || this.dpr !== d) {
      this.canvas.width = w
      this.canvas.height = h
      this.dpr = d
    }
    if (!tell) return
    this.e.resize(w, h, d)
    const key = [w, h, r.left, r.top, innerWidth, innerHeight, this.covered].join()
    if (key !== this.edges) { this.edges = key; this.command('options', { safe: notches(r).map((v, i) => (i === 1 ? Math.max(v, this.covered) : v)) }) }
  }
  private tick = (now: number) => {
    requestAnimationFrame(this.tick)
    if (!this.running) { this.last = now; return }
    const dt = Math.min(2, (now - this.last) / 1000 || 1 / 60)
    this.last = now
    this.fit()
    this.gamepad()
    this.e.frame(dt)
    const e = this.e.take(false) as EngineEvent[]
    if (e.length) this.onEvents(e)
    if (document.pointerLockElement === this.canvas && !this.e.wantsMouse) { this.letGo = true; document.exitPointerLock() }
    this.onFrame(dt)
  }
  private gamepad() {
    const p = navigator.getGamepads?.().find((g) => g?.connected)
    if (!p) return
    this.e.gamepad(p.axes[0] ?? 0, p.axes[1] ?? 0, p.axes[2] ?? 0, p.axes[3] ?? 0)
    ;['space', 'e', 'f', 'shift', 'c', 'n', 'down', 'up', '', 'escape', '', '', 'up', 'down', 'left', 'right'].forEach((k, i, all) => {
      const d = k !== '' && all.some((o, j) => o === k && (p.buttons[j]?.pressed || (p.buttons[j]?.value ?? 0) > 0.3))
      if (d !== !!this.pads[i]) this.key(k, d)
      this.pads[i] = d
    })
  }
  key(name: string, down: boolean) { this.e.key(name, down ? 1 : 0) }

  private listen() {
    const c = this.canvas
    c.style.touchAction = 'none'
    const at = (e: PointerEvent): [number, number] => { const r = c.getBoundingClientRect(); return [(e.clientX - r.left) * this.dpr, (e.clientY - r.top) * this.dpr] }
    const send = (t: number, e: PointerEvent) => { const [x, y] = at(e); this.e.pointer(t, e.pointerId % 1000003, x, y, e.button < 0 ? 0 : e.button, e.pointerType === 'mouse' ? 0 : 1, e.shiftKey || e.metaKey || e.ctrlKey ? 1 : 0) }
    c.addEventListener('pointerdown', (e) => {
      e.preventDefault()
      ;(document.activeElement as HTMLElement | null)?.blur?.()
      this.resumeAudio()
      if (this.playing && e.pointerType === 'mouse' && this.e.wantsMouse && document.pointerLockElement !== c) {
        try { void Promise.resolve(c.requestPointerLock?.()).catch(() => {}) } catch { /* dragging still turns the view */ }
      }
      try { c.setPointerCapture(e.pointerId) } catch { /* the pointer is already gone */ }
      send(0, e)
    })
    c.addEventListener('pointermove', (e) => {
      if (document.pointerLockElement === c) this.e.look(e.movementX, e.movementY)
      else send(1, e.getCoalescedEvents?.().at(-1) ?? e)
    })
    c.addEventListener('pointerup', (e) => send(2, e))
    c.addEventListener('pointercancel', (e) => send(3, e))
    c.addEventListener('contextmenu', (e) => e.preventDefault())
    c.addEventListener('wheel', (e) => {
      e.preventDefault()
      const k = e.deltaMode === 1 ? 24 : 1
      // a trackpad scrolls in both directions and pinches with ctrl; a mouse wheel zooms
      this.e.wheel(e.deltaX * k, e.deltaY * k, e.ctrlKey || e.deltaMode === 1 || (e.deltaX === 0 && Math.abs(e.deltaY) >= 50) ? 1 : 0)
    }, { passive: false })
    // browsers keep the Escape key that frees the mouse to themselves, but the game wants it for its pause menu
    document.addEventListener('pointerlockchange', () => {
      if (document.pointerLockElement) { this.letGo = false; return }
      if (this.playing && !this.letGo) { this.freed = performance.now(); this.key('escape', true); this.key('escape', false) }
      this.letGo = false
    })
    addEventListener('keydown', (e) => {
      const k = keyName(e)
      if (!k || e.repeat || !this.keyboard(e) || (k === 'escape' && performance.now() - this.freed < 200)) return
      if (this.playing && [' ', 'ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight', 'Tab'].includes(e.key)) e.preventDefault()
      this.held.add(k)
      this.key(k, true)
    })
    addEventListener('keyup', (e) => { const k = keyName(e); if (this.held.delete(k)) this.key(k, false) })
    const drop = () => { for (const k of this.held) this.key(k, false); this.held.clear(); this.e.blur() }
    addEventListener('blur', drop)
    document.addEventListener('visibilitychange', () => { if (document.hidden) drop(); if (this.heard) this.e.sound(!document.hidden) })
  }
}

/** How much of the picture lies under a notch, round corners or the home bar: left, top, right, bottom. */
function notches(r: DOMRect): number[] {
  const e = document.createElement('div')
  e.style.cssText = 'position:fixed;visibility:hidden;padding:env(safe-area-inset-top,0px) env(safe-area-inset-right,0px) env(safe-area-inset-bottom,0px) env(safe-area-inset-left,0px)'
  document.body.append(e)
  const s = getComputedStyle(e), n = (v: string) => parseFloat(v) || 0
  const out = [n(s.paddingLeft) - r.left, n(s.paddingTop) - r.top, n(s.paddingRight) - (innerWidth - r.right), n(s.paddingBottom) - (innerHeight - r.bottom)]
  e.remove()
  return out.map((v) => Math.max(0, v))
}
export function dataBytes(url: string): Uint8Array {
  const s = atob(url.slice(url.indexOf(',') + 1)), b = new Uint8Array(s.length)
  for (let i = 0; i < s.length; i++) b[i] = s.charCodeAt(i)
  return b
}
/** A sensible starting quality. The engine then lowers its resolution by itself if frames are slow. */
export function guessQuality(card = ''): number {
  const gl = card ? null : document.createElement('canvas').getContext('webgl2')
  const info = gl?.getExtension('WEBGL_debug_renderer_info')
  const name = card || String((info && gl?.getParameter(info.UNMASKED_RENDERER_WEBGL)) || gl?.getParameter(gl.RENDERER) || '')
  gl?.getExtension('WEBGL_lose_context')?.loseContext()
  if (/swiftshader|llvmpipe|software|basic render/i.test(name)) return 0
  if (matchMedia('(pointer: coarse)').matches || /intel|mali|adreno/i.test(name)) return 1
  return 2
}
