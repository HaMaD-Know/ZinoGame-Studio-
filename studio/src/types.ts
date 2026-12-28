/** The project document. The Studio owns it; the engine gets a copy of every change. */
export type V3 = [number, number, number]
export type Part = Record<string, unknown>
export type PartName = 'body' | 'player' | 'car' | 'light' | 'particles' | 'water' | 'terrain' | 'scatter' | 'sound' | 'text' | 'camera'
export type ClipProp = 'pos' | 'rot' | 'scale' | 'color' | 'glow' | 'opacity' | 'light' | 'event'
export interface ClipKey { t: number; v: V3 | number | string; ease?: string }
/** `to`: a child of the animated object by name. `bone`: a limb of a figure or a bone of a model. */
export interface ClipTrack { to?: string; bone?: string; prop: ClipProp; keys: ClipKey[] }
export interface Clip { name: string; length: number; loop?: boolean; tracks: ClipTrack[] }
export interface Obj {
  id: number
  name: string
  parent?: number
  tag?: string
  shape?: string
  pos: V3
  rot?: V3
  scale?: V3
  visible?: boolean
  shadow?: boolean
  locked?: boolean
  anim?: string
  animSpeed?: number
  mat?: Part
  body?: Part
  player?: Part
  car?: Part
  road?: Part
  onRoad?: Part
  light?: Part
  particles?: Part
  water?: Part
  terrain?: Part
  scatter?: Part
  sound?: Part
  text?: Part
  camera?: Part
  scripts?: string[]
  clips?: Clip[]
}
export interface Scene { id: string; name: string; env: Record<string, unknown>; objects: Obj[] }
export interface Script { id: string; name: string; mode: 'blocks' | 'cpp'; code: string; blocks?: unknown }
export interface Asset { id: string; name: string; type: 'model' | 'image' | 'sound'; data: string; anims?: string[]; size?: V3 }
export interface ShaderDoc { id: string; name: string; code: string }
/** One thing on a screen. Places are in units: the shorter side of the display is always 720. See engine/runtime/screens.h. */
export type UiType = 'text' | 'button' | 'image' | 'bar' | 'dial' | 'panel' | 'switch' | 'slider'
export interface UiItem {
  id: string
  name: string
  type: UiType
  x: number
  y: number
  w: number
  h: number
  pin: string            // t or b and l or r; c in the middle
  fixed?: boolean        // the pin was chosen by hand
  role?: string          // which part of a style it wears
  carry?: boolean        // boxes take along what lies on them
  text?: string
  do?: string
  to?: string
  [more: string]: unknown
}
export interface UiScreen { id: string; name: string; when?: 'open' | 'start' | 'win' | 'lose'; key?: string; scene?: string; pause?: boolean; back?: string; anim?: string; stagger?: number; items: UiItem[] }
export interface Project {
  name: string
  startScene: string
  scenes: Scene[]
  scripts: Script[]
  assets: Asset[]
  shaders: ShaderDoc[]
  screens?: UiScreen[]
  settings: { online?: string; challenge?: import('./challenge').ChallengeCfg; uiStyle?: string; music?: string; musicVolume?: number; orientation?: string; app?: { id: string; version: string; build: number; orientation: 'any' | 'landscape' | 'portrait'; icon?: string } }
}
export interface LogLine { kind: 'info' | 'warn' | 'error'; text: string; script?: string; line?: number; n: number }
export interface Problem { line: number; col: number; text: string }
export interface ApiFn { name: string; decl: string; doc: string; group: string; method: boolean }
