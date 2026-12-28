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

export class Host {
  playing = false
  onEvents: (e: EngineEvent[]) => void = () => {}
  /** Set to false to let the page keep the keyboard, for example while typing. */
  keyboard: (e: KeyboardEvent) => boolean = () => true
  onFrame: (dt: number) => void = () => {}
  running = true
  private last = 0
  private audio?: AudioContext
  private held = new Set<string>()
  private pads: boolean[] = []
  private constructor(readonly m: Module, readonly canvas: HTMLCanvasElement) {}

  /** `quality` 0 low to 3 ultra. Throws with a readable message when the device can't run the engine. */
  static async create(canvas: HTMLCanvasElement, quality: number, base = 'engine/', wasmBinary?: ArrayBuffer): Promise<Host> {
    const make = (globalThis as unknown as { createZino?: Factory }).createZino
    if (!make) throw new Error('The engine file did not load. Check the connection and reload the page.')
    const m = await make({ locateFile: (f: string) => base + f, wasmBinary, print: (t: string) => console.log(t), printErr: (t: string) => console.warn(t) })
    const h = new Host(m, canvas)
    if (!canvas.id) canvas.id = 'zino-view'
    h.fit(false)  // the canvas needs its size before the engine takes it over
    const r = h.str('_zino_init', '#' + canvas.id, quality)
    if (r) throw new Error(r === 3 ? 'The graphics driver could not start the engine: ' + (h.events()[0]?.text ?? 'unknown error') : 'This browser has no WebGL 2 with float textures, which the engine needs.')
    h.fit()
    if (matchMedia('(pointer: coarse)').matches) h.command('options', { touch: true })
    h.listen()
    requestAnimationFrame(h.tick)
    return h
  }

  /** Calls an engine function whose first argument is a string. */
  private str(fn: `_zino_${string}`, s: string, ...rest: number[]): number {
    const p = this.m.stringToNewUTF8(s)
    try { return this.m[fn](p, ...rest) } finally { this.m._free(p) }
  }
  command<T = unknown>(cmd: string, args: object = {}): T | undefined {
    const out = this.m.UTF8ToString(this.str('_zino_command', JSON.stringify({ cmd, ...args })))
    return out ? (JSON.parse(out) as T) : undefined
  }
  load(project: object) { this.str('_zino_load', JSON.stringify(project)) }
  play() { this.m._zino_play(); this.playing = true; this.resumeAudio() }
  stop() { this.m._zino_stop(); this.playing = false; if (document.pointerLockElement) { this.letGo = true; document.exitPointerLock() } }
  /** The mouse was let go by the game, not with the Escape key. */
  private letGo = false
  private freed = 0
  quality(q: number) { this.m._zino_quality(q) }
  api(): string { return this.m.UTF8ToString(this.m._zino_api()) }
  header(): string { return this.m.UTF8ToString(this.m._zino_header()) }
  addAsset(id: string, type: string, data: Uint8Array) {
    const p = this.m._malloc(data.length || 1), a = this.m.stringToNewUTF8(id), b = this.m.stringToNewUTF8(type)
    this.m.HEAPU8.set(data, p)
    this.m._zino_asset(a, b, p, data.length)
    for (const q of [p, a, b]) this.m._free(q)
  }
  /** Decodes any audio file the browser can read and hands the samples to the mixer. */
  async addSound(name: string, data: ArrayBuffer) {
    const ctx = new OfflineAudioContext(1, 1, 44100)
    const buf = await ctx.decodeAudioData(data)
    const mono = new Float32Array(buf.length)
    for (let c = 0; c < buf.numberOfChannels; c++) { const d = buf.getChannelData(c); for (let i = 0; i < d.length; i++) mono[i] += d[i] / buf.numberOfChannels }
    const p = this.m._malloc(mono.length * 4)
    this.m.HEAPF32.set(mono, p >> 2)
    this.str('_zino_sample', name, p, mono.length, buf.sampleRate)
    this.m._free(p)
  }
  events(): EngineEvent[] {
    const s = this.m.UTF8ToString(this.m._zino_events())
    return s ? JSON.parse(s) : []
  }

  /** Browsers only start sound after a click or tap, so every press calls this. */
  resumeAudio() {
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
    this.m._zino_resize(w, h, d)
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
    this.m._zino_frame(dt)
    const e = this.events()
    if (e.length) this.onEvents(e)
    if (document.pointerLockElement === this.canvas && !this.m._zino_wants_mouse()) { this.letGo = true; document.exitPointerLock() }
    this.onFrame(dt)
  }
  private gamepad() {
    const p = navigator.getGamepads?.().find((g) => g?.connected)
    if (!p) return
    this.m._zino_gamepad(p.axes[0] ?? 0, p.axes[1] ?? 0, p.axes[2] ?? 0, p.axes[3] ?? 0)
    ;['space', 'e', 'f', 'shift', 'c', 'n', 'down', 'up', '', 'escape', '', '', 'up', 'down', 'left', 'right'].forEach((k, i, all) => {
      const d = k !== '' && all.some((o, j) => o === k && (p.buttons[j]?.pressed || (p.buttons[j]?.value ?? 0) > 0.3))
      if (d !== !!this.pads[i]) this.key(k, d)
      this.pads[i] = d
    })
  }
  key(name: string, down: boolean) { this.str('_zino_key', name, down ? 1 : 0) }

  private listen() {
    const c = this.canvas
    c.style.touchAction = 'none'
    const at = (e: PointerEvent): [number, number] => { const r = c.getBoundingClientRect(); return [(e.clientX - r.left) * this.dpr, (e.clientY - r.top) * this.dpr] }
    const send = (t: number, e: PointerEvent) => { const [x, y] = at(e); this.m._zino_pointer(t, e.pointerId % 1000003, x, y, e.button < 0 ? 0 : e.button, e.pointerType === 'mouse' ? 0 : 1, e.shiftKey || e.metaKey || e.ctrlKey ? 1 : 0) }
    c.addEventListener('pointerdown', (e) => {
      e.preventDefault()
      ;(document.activeElement as HTMLElement | null)?.blur?.()
      this.resumeAudio()
      if (this.playing && e.pointerType === 'mouse' && this.m._zino_wants_mouse() && document.pointerLockElement !== c) {
        try { void Promise.resolve(c.requestPointerLock?.()).catch(() => {}) } catch { /* dragging still turns the view */ }
      }
      try { c.setPointerCapture(e.pointerId) } catch { /* the pointer is already gone */ }
      send(0, e)
    })
    c.addEventListener('pointermove', (e) => {
      if (document.pointerLockElement === c) this.m._zino_look(e.movementX, e.movementY)
      else send(1, e.getCoalescedEvents?.().at(-1) ?? e)
    })
    c.addEventListener('pointerup', (e) => send(2, e))
    c.addEventListener('pointercancel', (e) => send(3, e))
    c.addEventListener('contextmenu', (e) => e.preventDefault())
    c.addEventListener('wheel', (e) => {
      e.preventDefault()
      const k = e.deltaMode === 1 ? 24 : 1
      // a trackpad scrolls in both directions and pinches with ctrl; a mouse wheel zooms
      this.m._zino_wheel(e.deltaX * k, e.deltaY * k, e.ctrlKey || e.deltaMode === 1 || (e.deltaX === 0 && Math.abs(e.deltaY) >= 50) ? 1 : 0)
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
    const drop = () => { for (const k of this.held) this.key(k, false); this.held.clear(); this.m._zino_blur() }
    addEventListener('blur', drop)
    document.addEventListener('visibilitychange', () => { if (document.hidden) { drop(); void this.audio?.suspend() } else if (this.audio) void this.audio.resume() })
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
export function guessQuality(): number {
  const gl = document.createElement('canvas').getContext('webgl2')
  const info = gl?.getExtension('WEBGL_debug_renderer_info')
  const name = String((info && gl?.getParameter(info.UNMASKED_RENDERER_WEBGL)) || gl?.getParameter(gl.RENDERER) || '')
  gl?.getExtension('WEBGL_lose_context')?.loseContext()
  if (/swiftshader|llvmpipe|software|basic render/i.test(name)) return 0
  if (matchMedia('(pointer: coarse)').matches || /intel|mali|adreno/i.test(name)) return 1
  return 2
}
