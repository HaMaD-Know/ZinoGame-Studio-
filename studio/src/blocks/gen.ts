/** Turns saved blocks into Zino C++. Works on the plain JSON, so it needs no browser and is easy to test. */
import { DEF, DEFS, type Def, type Slot } from './defs.ts'

export interface BlockJson {
  type: string
  id?: string
  fields?: Record<string, any>
  inputs?: Record<string, { block?: BlockJson; shadow?: BlockJson }>
  next?: { block?: BlockJson }
  disabledReasons?: string[]
  x?: number
  y?: number
}
export interface BlocksState { blocks?: { blocks?: BlockJson[] }; variables?: { id: string; name: string; type?: string }[] }
export interface Generated { code: string; /** which block wrote each line; index 0 is line 1 */ lines: (string | undefined)[] }

const WORDS = `alignas alignof and asm auto bitand bitor bool break case catch char class compl const consteval constexpr continue decltype default delete do double else enum explicit export extern false final float for
friend goto if inline int long mutable namespace new noexcept not nullptr operator or override private protected public register return short signed sizeof static string struct switch template this throw true try typedef
typename union unsigned using vec3 vector virtual void volatile while xor Object self other key message dt cout endl std main start update onCollision onCollisionEnd onTrigger onTriggerEnd onClick onMessage onKey onDestroy`
export const RESERVED = new Set([...WORDS.split(/\s+/), ...DEFS.flatMap((d) => [...d.code.matchAll(/\b([a-z]\w*)\(/gi)].map((m) => m[1])), ...['round', 'floor', 'ceil', 'abs', 'sqrt', 'sin', 'cos', 'tan', 'min', 'max', 'radians', 'axisX', 'axisY', 'str', 'player', 'find']])

export function identifier(name: string): string {
  const parts = name.normalize('NFKD').replace(/[\u0300-\u036f]/g, '').split(/[^A-Za-z0-9_]+/).filter(Boolean)
  let s = parts.map((p, i) => (i ? p[0].toUpperCase() + p.slice(1) : p)).join('') || 'value'
  if (/^\d/.test(s)) s = '_' + s
  while (RESERVED.has(s)) s += '_'
  return s
}
export const quote = (s: string) => '"' + s.replace(/\\/g, '\\\\').replace(/"/g, '\\"').replace(/\n/g, '\\n').replace(/\r|\t/g, ' ') + '"'
const isInt = (s: string) => /^-?\d+$/.test(s)
const number = (v: unknown) => { const n = Number(v); return Number.isFinite(n) ? String(+n.toFixed(6)).replace(/^(-?\d+)(e.*)$/, '$1.0$2') : '0' }

interface Expr { code: string; prec: number; out: string }
const EMPTY: Record<string, Expr> = {
  num: { code: '0', prec: 20, out: 'num' }, text: { code: '""', prec: 20, out: 'text' }, any: { code: '""', prec: 20, out: 'text' }, bool: { code: 'false', prec: 20, out: 'bool' },
  obj: { code: 'self', prec: 20, out: 'obj' }, vec: { code: 'vec3(0, 0, 0)', prec: 20, out: 'vec' },
}
const VALUE = new Set(Object.keys(EMPTY))
export const isValue = (s: Slot) => VALUE.has(s.kind)

export function generate(state: BlocksState): Generated {
  const out: { text: string; id?: string }[] = []
  const vars = new Map<string, { name: string; type: string }>()
  const taken = new Set<string>(RESERVED)
  const unique = (n: string) => { let s = identifier(n), k = 2; while (taken.has(s)) s = identifier(n) + k++; taken.add(s); return s }
  for (const v of state.variables ?? []) vars.set(v.id, { name: unique(v.name), type: v.type || 'num' })
  const used = new Set<string>()
  const tops = (state.blocks?.blocks ?? []).filter((t) => !t.disabledReasons?.length)
  const funcs = new Map<string, { name: string; params: string[] }>()
  for (const t of tops) if (t.type === 'func') { const n = String(t.fields?.n ?? ''); if (!funcs.has(n)) funcs.set(n, { name: unique(n), params: String(t.fields?.p ?? '').split(/[,\s]+/).filter(Boolean).map(identifier) }) }

  const field = (b: BlockJson, s: Slot): string => {
    const v = b.fields?.[s.name]
    if (s.kind.startsWith('var:')) {
      const id = typeof v === 'object' && v ? v.id : v
      const known = vars.get(id)
      if (known) { used.add(id); return known.name }
      return identifier(String(v?.name ?? s.def))
    }
    return String(v ?? (s.kind.startsWith('menu:') ? s.kind.slice(5).split('|')[0] : s.def))
  }
  const value = (b: BlockJson, s: Slot): Expr => {
    const i = b.inputs?.[s.name], k = i?.block?.disabledReasons?.length ? i.shadow : i?.block ?? i?.shadow
    if (!k) return s.kind === 'obj' && s.def !== 'self' ? object(s.def) : EMPTY[s.kind]
    const e = expr(k)
    if (s.kind === 'text' && e.out !== 'text') return { code: `str(${e.code})`, prec: 20, out: 'text' }
    return e
  }
  const object = (v: string): Expr => ({ code: v === 'self' ? 'self' : v === 'player' ? 'player()' : v === 'other' ? 'other' : `find(${quote(v.replace(/^=/, ''))})`, prec: 20, out: 'obj' })
  const need = (e: Expr, p: number) => (e.prec < p ? `(${e.code})` : e.code)
  const text = (e: Expr) => (e.out !== 'text' ? { code: `str(${e.code})`, prec: 20, out: 'text' } : e)
  const realString = (e: Expr) => (e.code.startsWith('"') ? { ...e, code: `string(${e.code})`, prec: 20 } : e)

  function expr(b: BlockJson): Expr {
    const d = DEF.get(b.type)
    if (!d) return EMPTY.num
    const S = Object.fromEntries(d.slots.map((s) => [s.name, s]))
    const val = (n: string) => value(b, S[n]), f = (n: string) => field(b, S[n])
    const R = (code: string, prec = d.prec) => ({ code, prec, out: d.form as string })
    switch (b.type) {
      case 'num': { const n = number(f('v')); return R(n, n[0] === '-' ? 7 : 20) }
      case 'text': return R(quote(String(b.fields?.v ?? '')))
      case 'object': return object(f('v'))
      case 'axis': return R(f('a') === 'up/down' ? 'axisY()' : 'axisX()')
      case 'arith': {
        const op = f('op'), l = val('a'), r = val('b')
        if (op === '÷') {  // whole numbers must not lose their fraction, as they would in plain C++
          const a = isInt(l.code) && !isInt(r.code) ? { ...l, code: l.code + '.0' } : l, c = isInt(r.code) ? { ...r, code: r.code + '.0' } : r
          return R(`${a === l && c === r ? `float(${l.code})` : need(a, 6)} / ${need(c, 7)}`, 6)
        }
        return op === '×' ? R(`${need(l, 6)} * ${need(r, 7)}`, 6) : R(`${need(l, 5)} ${op} ${need(r, 6)}`, 5)
      }
      case 'compare': {
        const op = ({ '=': '==', '≠': '!=', '≤': '<=', '≥': '>=' } as Record<string, string>)[f('op')] ?? f('op')
        return R(`${need(val('a'), 5)} ${op} ${need(val('b'), 5)}`, op === '==' || op === '!=' ? 3 : 4)
      }
      case 'logic': { const and = f('op') === 'and', p = and ? 2 : 1, w = (e: Expr) => (e.prec === (and ? 1 : 2) ? `(${e.code})` : need(e, p)); return R(`${w(val('a'))} ${and ? '&&' : '||'} ${w(val('b'))}`, p) }
      case 'minmax': return R(`${f('f') === 'smaller' ? 'min' : 'max'}(${val('a').code}, ${val('b').code})`)
      case 'join': { const l = text(val('a')), r = text(val('b')); return R(`${need(l.code[0] === '"' && r.code[0] === '"' ? realString(l) : l, 5)} + ${need(r, 6)}`) }
      case 'text_equal': return R(`${need(realString(val('a')), 4)} == ${need(val('b'), 4)}`)
      case 'text_length': return R(`${need(realString(val('a')), 20)}.length()`)
      case 'param': return R(identifier(f('n')))
      case 'list_size': return R(`int(${f('v')}.size())`)
    }
    return R(fill(d, b, d.code))
  }
  /** Puts slots into a template, adding brackets only where C++ needs them. */
  function fill(d: Def, b: BlockJson, code: string): string {
    return code.replace(/(^|[^$\w])\$(\w+)(\.(?=[a-z]))?/g, (all, before: string, n: string, dot: string | undefined, at: number) => {
      const s = d.slots.find((k) => k.name === n)
      if (!s) return all
      if (!isValue(s)) {
        const v = field(b, s), inText = before === '"' || s.kind.startsWith('var:') || s.kind.startsWith('menu:') || (s.kind === 'menu_text' && d.type === 'cpp')
        return before + (inText ? (before === '"' ? quote(v).slice(1, -1) : v) : quote(v === 'none' ? '' : v)) + (dot ?? '')
      }
      const e = value(b, s)
      if (dot) return before + (e.code === 'self' && s.kind === 'obj' ? '' : need(e, 20) + '.')
      const rest = code.slice(at + all.length), prev = code.slice(0, at + before.length).trimEnd().slice(-1)
      if (/[(,[]/.test(prev) && /^\s*[),\];]/.test(rest)) return before + e.code
      if (prev === '=' && rest.startsWith(';') && !/[<>]=\s*$/.test(code.slice(0, at + before.length))) return before + e.code
      if (prev === '!') return before + need(e, 7)
      if (/[<=]/.test(prev)) return before + need(e, 5)
      return before + need(e, Math.min(20, d.prec + (at > 0 ? 1 : 0)))
    })
  }

  const loops: string[] = []
  function stack(b: BlockJson | undefined, depth: number) {
    for (; b; b = b.next?.block) if (!b.disabledReasons?.length) statement(b, depth)
  }
  function statement(b: BlockJson, depth: number) {
    const d = DEF.get(b.type)
    const put = (text: string, at = depth) => out.push({ text: '  '.repeat(at) + text, id: b.id })
    if (!d) return
    if (b.type === 'call') {
      const fn = funcs.get(String(b.fields?.n ?? ''))
      if (fn) put(`${fn.name}(${fn.params.slice(0, 3).map((_, i) => value(b, d.slots[i + 1]).code).join(', ')});`)
      return
    }
    if (b.type === 'cpp') { for (const l of String(b.fields?.code ?? '').split('\n')) put(l); return }
    let code = d.code
    const loop = code.includes('int $i')
    if (loop) { const n = 'ijkmnpqrstuvw'[loops.length] ?? 'i' + loops.length; loops.push(n); code = code.replace(/\$i\b/g, n) }
    const parts = code.split(/\$\{(\w+)\}(?:\+(.*?)\+)?/)
    for (let i = 0; i < parts.length; i += 3) {
      put(fill(d, b, parts[i]))
      if (i + 1 < parts.length) {
        stack(b.inputs?.[parts[i + 1]]?.block, depth + 1)
        if (parts[i + 2]) put(parts[i + 2], depth + 1)
      }
    }
    if (loop) loops.pop()
  }

  const counts: Record<string, number> = {}
  const handler = (n: string, args: string) => { const k = (counts[n] = (counts[n] ?? 0) + 1); return `void ${n}${k > 1 ? '_' + k : ''}(${args}) {` }
  for (const t of tops) {
    const d = DEF.get(t.type)
    if (d?.form !== 'hat') continue
    const put = (text: string) => out.push({ text, id: t.id })
    const body = t.next?.block
    const f = (n: string) => field(t, d.slots.find((s) => s.name === n)!)
    const guarded = (head: string, cond: string) => {
      put(head)
      if (cond) { put(`  if (${cond}) {`); stack(body, 2); put('  }') } else stack(body, 1)
      put('}')
    }
    put('')
    switch (t.type) {
      case 'on_start': case 'on_update': case 'on_click': case 'on_destroy': {
        const m = /void (\w+)\((.*)\)/.exec(d.code)!
        guarded(handler(m[1], m[2]), '')
        break
      }
      case 'on_every':
        put(handler('start', ''))
        put('  while (true) {')
        put(`    wait(${value(t, d.slots[0]).code});`)
        stack(body, 2)
        put('  }')
        put('}')
        break
      case 'on_key': guarded(handler('onKey', 'string key'), `key == ${quote(f('key'))}`); break
      case 'on_button': guarded(handler('onButton', 'string name'), `name == ${quote(f('n'))}`); break
      case 'on_change': guarded(handler('onChange', 'string name, float value'), `name == ${quote(f('n'))}`); break
      case 'on_screen': guarded(handler('onScreen', 'string name'), `name == ${quote(f('n'))}`); break
      case 'on_message': guarded(handler('onMessage', 'string message'), `message == ${quote(f('m'))}`); break
      case 'on_touch': case 'on_leave': {
        const who = f('who'), tag = quote(f('tag')), end = t.type === 'on_leave'
        const n = unique(end ? 'whenLeft' : 'whenTouched')
        guarded(`void ${n}(Object other) {`, who === 'the player' ? 'other == player()' : who === 'tag' ? `other.hasTag(${tag})` : who === 'name' ? `other.name() == ${tag}` : '')
        for (const ev of end ? ['onCollisionEnd', 'onTriggerEnd'] : ['onCollision', 'onTrigger']) put(handler(ev, 'Object other').replace(/\{$/, `{ ${n}(other); }`))
        break
      }
      case 'func': {
        const fn = funcs.get(String(t.fields?.n ?? ''))!
        guarded(`void ${fn.name}(${fn.params.map((p) => 'float ' + p).join(', ')}) {`, '')
        break
      }
    }
  }
  const C: Record<string, (n: string) => string> = { num: (n) => `float ${n} = 0;`, text: (n) => `string ${n} = "";`, obj: (n) => `Object ${n};`, list: (n) => `vector<float> ${n};` }
  const head: { text: string; id?: string }[] = [{ text: '#include "zino.h"' }]
  const decl = [...vars].filter(([id]) => used.has(id)).map(([, v]) => ({ text: (C[v.type] ?? C.num)(v.name) }))
  if (decl.length) head.push({ text: '' }, ...decl)
  const all = [...head, ...out]
  return { code: all.map((l) => l.text).join('\n') + '\n', lines: all.map((l) => l.id) }
}
