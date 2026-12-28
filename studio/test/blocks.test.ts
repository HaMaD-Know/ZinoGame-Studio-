import { execFileSync } from 'node:child_process'
import { existsSync, mkdtempSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { describe, expect, it } from 'vitest'
import { DEFS } from '../src/blocks/defs'
import { generate, identifier, quote, type BlockJson } from '../src/blocks/gen'
import { mk, program } from '../src/blocks/make'

const body = (...s: BlockJson[]) => generate(program([mk('on_start'), ...s])).code.split('\n').slice(3, -2).map((l) => l.slice(2)).join('\n')

describe('C++ from blocks', () => {
  it('writes plain, readable calls', () => {
    expect(body(mk('move_by', { x: 1, y: 0, z: -2.5 }))).toBe('move(1, 0, -2.5);')
    expect(body(mk('say', { o: 'player', t: 'Hi "you"' }))).toBe('player().say("Hi \\"you\\"", 3);')
    expect(body(mk('destroy', { o: '=Red door' }))).toBe('find("Red door").destroy();')
    expect(body(mk('glide_by', { p: [0, 3, 0], t: 2 }))).toBe('glideTo(position() + vec3(0, 3, 0), 2);')
    expect(body(mk('set_particles', { p: 'none' }))).toBe('setParticles("");')
  })
  it('keeps the order of maths', () => {
    const add = () => mk('arith', { a: 1, op: '+', b: 2 })
    expect(body(mk('wait', { t: mk('arith', { a: add(), op: '×', b: add() }) }))).toBe('wait((1 + 2) * (1 + 2));')
    expect(body(mk('wait', { t: mk('arith', { a: 9, op: '-', b: add() }) }))).toBe('wait(9 - (1 + 2));')
    expect(body(mk('wait', { t: mk('arith', { a: 1, op: '÷', b: 2 }) }))).toBe('wait(1 / 2.0);')
    expect(body(mk('wait', { t: mk('arith', { a: mk('score'), op: '÷', b: mk('count_tag') }) }))).toBe('wait(float(score()) / countTag("enemy"));')
    const c = (op: string) => mk('compare', { a: mk('score'), op, b: 3 })
    expect(body(mk('if', { c: mk('not', { a: mk('logic', { a: c('≥'), op: 'or', b: c('=') }) }) }))).toBe('if (!(score() >= 3 || score() == 3)) {\n}')
  })
  it('joins text and numbers', () => {
    expect(body(mk('print', { t: mk('join', { a: 'Score: ', b: mk('score') }) }))).toBe('print("Score: " + str(score()));')
    expect(body(mk('print', { t: mk('join', { a: 'a', b: 'b' }) }))).toBe('print(string("a") + "b");')
  })
  it('nests loops with their own counters', () => {
    expect(body(mk('repeat', { n: 2, body: [mk('repeat', { n: 3, body: [mk('jump')] })] }))).toBe('for (int i = 0; i < 2; i++) {\n  for (int j = 0; j < 3; j++) {\n    jump(2);\n  }\n}')
  })
  it('declares the variables it uses and numbers repeated events', () => {
    const g = generate(program([mk('on_start'), mk('var_set_num', { v: 'my speed', x: 4 })], [mk('on_every', { t: 2 }), mk('var_change', { v: 'my speed' })], [mk('on_touch'), mk('destroy')]))
    expect(g.code).toContain('float mySpeed = 0;')
    expect(g.code).toContain('void start_2() {\n  while (true) {\n    wait(2);\n    mySpeed += 1;')
    expect(g.code).toContain('void onTrigger(Object other) { whenTouched(other); }')
    expect(g.lines.length).toBe(g.code.split('\n').length - 1)
  })
  it('listens to buttons and switches of screens', () => {
    const g = generate(program([mk('on_button', { n: 'Play "it"' }), mk('hide_top')], [mk('on_change', { n: 'Hard' }), mk('set_game', { n: 'lives', v: 1 })])).code
    expect(g).toContain('void onButton(string name) {\n  if (name == "Play \\"it\\"") {\n    hideScreen();\n  }\n}')
    expect(g).toContain('void onChange(string name, float value) {\n  if (name == "Hard") {\n    setShared("lives", 1);')
  })
  it('makes safe names', () => {
    expect(identifier('2 fast!')).toBe('_2Fast')
    expect(identifier('été')).toBe('ete')
    expect(identifier('jump')).toBe('jump_')
    expect(quote('a\\b"c')).toBe('"a\\\\b\\"c"')
  })
})

// The engine itself has the last word: every block, with its default slots, must compile.
const player = join(__dirname, '../../build/native/zino_player')
describe.skipIf(!existsSync(player))('every block compiles', () => {
  const dir = mkdtempSync(join(tmpdir(), 'zino-'))
  it('in one go', () => {
    const scripts = DEFS.filter((d) => d.type !== 'func' && d.type !== 'param').map((d) => {
      const hat = d.form === 'hat' ? d.type : JSON.stringify(mk(d.type)).includes('"other"') ? 'on_touch' : d.type === 'dt' ? 'on_update' : 'on_start'
      const into: Record<string, () => BlockJson> = {
        num: () => mk('wait', { t: mk(d.type) }), text: () => mk('print', { t: mk(d.type) }), bool: () => mk('wait_until', { c: mk(d.type) }), obj: () => mk('destroy', { o: mk(d.type) }), vec: () => mk('go_to', { p: mk(d.type) }),
      }
      return { id: d.type, name: d.type, code: generate(program([mk(hat), ...(d.form === 'hat' ? [mk('jump')] : [into[d.form] ? into[d.form]() : mk(d.type)])])).code }
    })
    scripts.push({ id: 'func', name: 'func', code: generate(program([mk('func', { n: 'big jump', p: 'size, speed' }), mk('jump', { h: mk('param', { n: 'size' }) })], [mk('on_start'), mk('call', { n: 'big jump', a: 3 })])).code })
    const file = join(dir, 'all.zino')
    writeFileSync(file, JSON.stringify({ name: 'all', scenes: [], scripts }))
    let problems = ''
    try { execFileSync(player, ['--native', file], { stdio: 'pipe', maxBuffer: 1e8 }) } catch (e) { problems = String((e as { stderr: Buffer }).stderr) }
    expect(problems).toBe('')
  })
})
