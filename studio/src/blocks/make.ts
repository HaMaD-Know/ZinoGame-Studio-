/** Short-hand for writing saved blocks by hand: used by the toolbox, the ready-made objects and the sample games. */
import { DEF, type Slot } from './defs.ts'
import { isValue, type BlockJson, type BlocksState } from './gen.ts'

type Arg = string | number | boolean | BlockJson | BlockJson[] | [number, number, number]
let n = 0
export const shadowOf = (s: Slot, v?: Arg): BlockJson | undefined => {
  switch (s.kind) {
    case 'num': return { type: 'num', fields: { v: Number(v ?? (s.def || 0)) } }
    case 'text': case 'any': return typeof v === 'number' || (v === undefined && /^\d+$/.test(s.def)) ? { type: 'num', fields: { v: Number(v ?? s.def) } } : { type: 'text', fields: { v: String(v ?? s.def) } }
    case 'obj': return { type: 'object', fields: { v: String(v ?? s.def) } }
    case 'vec': { const p = Array.isArray(v) ? (v as number[]) : (s.def || '0,0,0').split(',').map(Number); return { type: 'vec', inputs: Object.fromEntries(['x', 'y', 'z'].map((k, i) => [k, { shadow: { type: 'num', fields: { v: p[i] } } }])) } }
  }
}
/** mk('move_by', {x: 2, o: 'player'}) */
export function mk(type: string, args: Record<string, Arg> = {}): BlockJson {
  const d = DEF.get(type)
  if (!d) throw new Error('No block called ' + type)
  for (const k in args) if (!d.slots.some((s) => s.name === k)) throw new Error(`${type} has no slot ${k}`)
  const b: BlockJson = { type, id: 'b' + ++n, fields: {}, inputs: {} }
  for (const s of d.slots) {
    const v = args[s.name]
    if (s.kind === 'body') { if (Array.isArray(v) && v.length) b.inputs![s.name] = { block: chain(v as BlockJson[]) } }
    else if (isValue(s)) {
      const isBlock = typeof v === 'object' && !Array.isArray(v)
      const shadow = shadowOf(s, isBlock ? undefined : v)
      if (shadow || isBlock) b.inputs![s.name] = { ...(shadow && { shadow }), ...(isBlock && { block: v as BlockJson }) }
    } else if (s.kind.startsWith('var:')) b.fields![s.name] = { name: String(v ?? s.def), type: s.kind.slice(4), id: 'v_' + s.kind.slice(4) + '_' + String(v ?? s.def) }
    else b.fields![s.name] = v ?? (s.kind.startsWith('menu:') ? s.kind.slice(5).split('|')[0] : s.kind === 'number' ? Number(s.def) : s.def)
  }
  return b
}
export function chain(list: BlockJson[]): BlockJson {
  for (let i = 0; i + 1 < list.length; i++) list[i].next = { block: list[i + 1] }
  return list[0]
}
/** Stacks of blocks, each starting with an event, laid out under each other. */
export function program(...stacks: BlockJson[][]): BlocksState {
  const vars = new Map<string, { id: string; name: string; type: string }>()
  const height = (b?: BlockJson): number => (b ? 52 + Object.values(b.inputs ?? {}).reduce((a, i) => a + (DEF.get(i.block?.type ?? '')?.form === 'do' || DEF.get(i.block?.type ?? '')?.form === 'end' ? height(i.block) + 24 : 0), 0) + height(b.next?.block) : 0)
  const walk = (b?: BlockJson) => {
    if (!b) return
    for (const [k, f] of Object.entries(b.fields ?? {})) if (f && typeof f === 'object') { vars.set(f.id, { id: f.id, name: f.name, type: f.type }); b.fields![k] = { id: f.id } }
    for (const i of Object.values(b.inputs ?? {})) { walk(i.block); walk(i.shadow) }
    walk(b.next?.block)
  }
  let y = 24
  const blocks = stacks.map((s) => { const b = chain(s); walk(b); b.x = 24; b.y = y; y += height(b) + 36; return b })
  return { blocks: { languageVersion: 0, blocks } as BlocksState['blocks'], variables: [...vars.values()] }
}
