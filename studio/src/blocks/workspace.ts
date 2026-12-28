/** Teaches Blockly the block language from defs.ts and gives it the Studio's look. */
import * as Blockly from 'blockly/core'
import * as En from 'blockly/msg/en'
import { CATEGORIES, CHOICES, DEFS, type Def, type Slot } from './defs.ts'
import { isValue, type BlocksState } from './gen.ts'
import { mk, shadowOf } from './make.ts'

/** What drop-downs offer that depends on the open project. */
export const context = { objects: () => [] as string[], scenes: () => [] as string[], sounds: () => [] as string[], pictures: () => [] as string[], screens: () => [] as string[], items: (_types?: string[]) => [] as string[], anims: () => [] as string[] }
type Option = [string, string]
const nice = (s: string) => s.replace(/(\D)(\d)$/, '$1 $2')
const objectLabel = (v: string) => ({ self: 'this object', player: 'the player', other: 'the other one' })[v] ?? v.replace(/^=/, '')

/** A drop-down that keeps a value it doesn't know, such as an object that was deleted. */
class Choice extends Blockly.FieldDropdown {
  private current?: (v: string) => void
  private label: (v: string) => string
  constructor(options: () => Option[], label: (v: string) => string, value: string) {
    let now = value  // the menu is first asked for before the field itself exists
    super(() => { const o = options(); return now && !o.some((k) => k[1] === now) ? [...o, [label(now), now]] : o.length ? o : [['(nothing yet)', '']] })
    this.label = label
    this.current = (v) => { now = v }
    this.setValue(value)
  }
  protected override doClassValidation_(v?: string): string | null { return v == null ? null : String(v) }
  protected override doValueUpdate_(v: string) {
    this.current?.(v)
    super.doValueUpdate_(v)
    ;(this as unknown as { selectedOption: Option }).selectedOption = [(this.label ?? String)(v), v]
    this.isDirty_ = true
  }
}
const SWATCHES = ['#ffffff', '#c9ccd2', '#7f8794', '#2b2430', '#8a5a3b', '#d6203a', '#ff6a2b', '#ffc21a', '#fff27a', '#6cc04a', '#1f8f4e', '#21c7a8', '#6cd0ff', '#2f7bff', '#5a3fd6', '#a058d6', '#ff5fa2', '#ffd9c2']
class Colour extends Blockly.Field<string | undefined> {
  override SERIALIZABLE = true
  constructor(v: string) { super(Blockly.Field.SKIP_SETUP); this.size_ = new Blockly.utils.Size(34, 24); this.setValue(v) }
  override isFullBlockField() { return false }
  protected override initView() { this.createBorderRect_(); this.borderRect_!.style.fillOpacity = '1'; this.borderRect_!.style.stroke = '#fff'; this.borderRect_!.style.strokeWidth = '1.5' }
  override applyColour() { if (this.borderRect_) this.borderRect_.style.fill = this.getValue() ?? '#fff' }
  protected override render_() { this.size_ = new Blockly.utils.Size(34, 24); this.positionBorderRect_(); this.applyColour() }
  protected override doClassValidation_(v?: string): string | null { return v && /^#[0-9a-f]{6}$/i.test(v) ? v.toLowerCase() : null }
  protected override getText_() { return this.getValue() ?? null }
  protected override showEditor_() {
    Blockly.DropDownDiv.hideWithoutAnimation()
    Blockly.DropDownDiv.clearContent()
    const box = document.createElement('div')
    box.className = 'swatches'
    for (const c of SWATCHES) {
      const b = document.createElement('button')
      b.style.background = c
      b.ariaLabel = c
      b.onclick = () => { this.setValue(c); Blockly.DropDownDiv.hideIfOwner(this) }
      box.append(b)
    }
    const own = document.createElement('input')
    own.type = 'color'
    own.ariaLabel = 'Any colour'
    own.value = this.getValue() ?? '#ffffff'
    own.oninput = () => this.setValue(own.value)
    box.append(own)
    Blockly.DropDownDiv.getContentDiv().append(box)
    Blockly.DropDownDiv.setColour('#33273a', '#4b3b54')
    Blockly.DropDownDiv.showPositionedByField(this)
  }
}

function functionsIn(ws: Blockly.Workspace | null): Option[] {
  const names = new Set((ws ? [...ws.getBlocksByType('func'), ...(((ws as Blockly.WorkspaceSvg).options?.parentWorkspace ?? ws) as Blockly.Workspace).getBlocksByType('func')] : []).map((b) => String(b.getFieldValue('n'))))
  return [...names].map((n) => [n, n])
}
function makeField(s: Slot, block: Blockly.Block): Blockly.Field {
  const list = (l: () => string[], label = nice): Choice => new Choice(() => l().map((v) => [label(v), v]), label, s.def)
  const first = (l: () => string[]) => new Choice(() => l().map((v): Option => [v, v]), String, s.def || (l()[0] ?? ''))
  if (s.kind === 'number') return new Blockly.FieldNumber(s.def)
  if (s.kind === 'words' || s.kind === 'menu_text') return new Blockly.FieldTextInput(s.def)
  if (s.kind.startsWith('menu:')) return new Blockly.FieldDropdown(s.kind.slice(5).split('|').map((v): Option => [v, v]))
  if (s.kind.startsWith('var:')) { const t = s.kind.slice(4); return new Blockly.FieldVariable(s.def || { num: 'number', text: 'words', obj: 'thing', list: 'list' }[t]!, undefined, [t], t) }
  switch (s.kind) {
    case 'color': return new Colour(s.def)
    case 'object': return list(() => ['self', 'player', 'other', ...context.objects().map((n) => '=' + n)], objectLabel)
    case 'name': return list(context.objects, String)
    case 'scene': return list(context.scenes, String)
    case 'picture': return first(context.pictures)
    case 'uiscreen': return first(context.screens)
    case 'uiitem': { const only = ({ on_button: ['button'], on_change: ['switch', 'slider'], ui_value: ['switch', 'slider', 'bar', 'dial'], ui_set: ['switch', 'slider', 'bar', 'dial'] } as Record<string, string[]>)[block.type]; return first(() => context.items(only)) }
    case 'sound': return list(() => [...context.sounds(), ...CHOICES.sound])
    case 'anim': return list(() => [...new Set([...context.anims(), ...CHOICES.anim])], (v) => (CHOICES.anim.includes(v) ? nice(v) : v))
    case 'func': return new Choice(() => functionsIn(block.workspace), String, '')
  }
  return list(() => CHOICES[s.kind] ?? [])
}
function init(this: Blockly.Block, d: Def) {
  const parts = d.text.split(/(\{\w+(?::[^}]+)?\})/)
  let waiting: (string | Blockly.Field)[] = [], k = 0
  const flush = (i: Blockly.Input) => { for (const f of waiting) i.appendField(f as string, typeof f === 'string' ? undefined : (f as any).slot); waiting = [] }
  for (const p of parts) {
    if (!p.startsWith('{')) { if (p.trim()) waiting.push(p.trim()); continue }
    const s = d.slots[k++]
    if (s.kind === 'body') { if (waiting.length) flush(this.appendDummyInput()); this.appendStatementInput(s.name) }
    else if (isValue(s)) flush(this.appendValueInput(s.name).setCheck(s.kind === 'text' || s.kind === 'any' ? null : s.kind))
    else { const f = makeField(s, this); (f as any).slot = s.name; waiting.push(f) }
  }
  if (waiting.length) flush(this.appendDummyInput())
  this.setInputsInline(true)
  this.setStyle(d.type === 'object' ? 'pick' : d.cat.toLowerCase())
  const who = this.getField('who'), tag = this.getField('tag')
  if (who && tag) {  // the word only matters when it says which tag or name
    const show = (v: string) => { const on = v === 'tag' || v === 'name'; if (tag.isVisible() !== on) { tag.setVisible(on); (this as Blockly.BlockSvg).queueRender?.() } return undefined }
    who.setValidator(show)
    show(String(who.getValue()))
  }
  if (d.tip) this.setTooltip(d.tip)
  if (d.form === 'hat') { this.setNextStatement(true); (this as any).hat = 'cap' }
  else if (d.form === 'do' || d.form === 'end') { this.setPreviousStatement(true); if (d.form === 'do') this.setNextStatement(true) }
  else this.setOutput(true, d.form)
}

let ready = false
export function setup() {
  if (ready) return
  ready = true
  Blockly.setLocale(En as unknown as Record<string, string>)
  for (const d of DEFS) Blockly.Blocks[d.type] = { init(this: Blockly.Block) { init.call(this, d) } }
}
const shade = (hex: string, k: number) => '#' + [1, 3, 5].map((i) => Math.max(0, Math.min(255, Math.round(parseInt(hex.slice(i, i + 2), 16) * k))).toString(16).padStart(2, '0')).join('')
const styles = Object.fromEntries(CATEGORIES.map(([n, c]) => [n.toLowerCase(), { colourPrimary: c, colourSecondary: shade(c, 0.86), colourTertiary: shade(c, 0.72), hat: '' }]))
styles.pick = { colourPrimary: '#5c4867', colourSecondary: '#5c4867', colourTertiary: '#8a7396', hat: '' }
const theme = Blockly.Theme.defineTheme('zino', {
  name: 'zino', base: Blockly.Themes.Zelos,
  blockStyles: styles,
  categoryStyles: Object.fromEntries(CATEGORIES.map(([n, c]) => [n.toLowerCase(), { colour: c }])),
  componentStyles: { workspaceBackgroundColour: '#1d1622', toolboxBackgroundColour: '#2a2030', toolboxForegroundColour: '#f3ecf4', flyoutBackgroundColour: '#33273a', flyoutForegroundColour: '#f3ecf4', flyoutOpacity: 0.97, scrollbarColour: '#6b5a75', scrollbarOpacity: 0.7, insertionMarkerColour: '#ffffff', insertionMarkerOpacity: 0.35 },
  fontStyle: { family: 'Rubik, system-ui, sans-serif', weight: '500', size: 11 },
} as unknown as Blockly.Theme)

const TYPES: [string, string][] = [['num', 'number'], ['text', 'text'], ['obj', 'object'], ['list', 'list']]
const clean = (b: object) => JSON.parse(JSON.stringify(b, (k, v) => (k === 'id' ? undefined : v)))
const entry = (type: string) => { const { type: t, fields, inputs } = clean(mk(type)); const d = DEFS.find((k) => k.type === type)!; for (const s of d.slots) if (s.kind.startsWith('var:') || ['uiitem', 'uiscreen', 'picture'].includes(s.kind)) delete fields[s.name]; return { kind: 'block', type: t, fields, inputs } }
function variables(ws: Blockly.WorkspaceSvg): object[] {
  const out: object[] = []
  for (const [t, label] of TYPES) out.push({ kind: 'button', text: `New ${label}`, callbackkey: 'new_' + t })
  for (const [t] of TYPES) {
    const vars = ws.getVariableMap().getVariablesOfType(t)
    if (!vars.length) continue
    const fix = (type: string, v = vars[0]) => { const e = entry(type) as any; e.fields = { ...e.fields, v: { id: v.getId(), name: v.getName(), type: t } }; return e }
    if (t === 'list') out.push(...['list_add', 'list_get', 'list_size', 'list_set', 'list_clear'].map((b) => fix(b)))
    else out.push(...vars.map((v) => fix('var_' + t, v)), fix('var_set_' + t), ...(t === 'num' ? [fix('var_change')] : []))
  }
  return out
}
const toolbox = {
  kind: 'categoryToolbox',
  contents: CATEGORIES.map(([name]) => (name === 'Variables' ? { kind: 'category', name, categorystyle: name.toLowerCase(), custom: 'ZVARS' } : { kind: 'category', name, categorystyle: name.toLowerCase(), contents: DEFS.filter((d) => d.cat === name && d.type !== 'num' && d.type !== 'object' || (d.cat === name && (d.type === 'object' || d.type === 'num'))).map((d) => entry(d.type)) })),
}
/** The page has no pop-up dialogs of the browser, so the Studio passes its own. */
export function setAsk(ask: (question: string, value: string) => Promise<string | null>) { Blockly.dialog.setPrompt((m, d, done) => void ask(m, d).then(done)) }

export function inject(div: HTMLElement): Blockly.WorkspaceSvg {
  setup()
  const small = matchMedia('(max-width: 860px)').matches
  const ws = Blockly.inject(div, {
    renderer: 'zelos', theme, media: 'blockly/', sounds: false, trashcan: true, toolbox: toolbox as Blockly.utils.toolbox.ToolboxDefinition,
    grid: { spacing: 28, length: 2, colour: '#3a2d42', snap: false }, move: { scrollbars: true, drag: true, wheel: true }, zoom: { controls: true, wheel: false, pinch: true, startScale: small ? 0.7 : 0.85, minScale: 0.35, maxScale: 1.6 },
  })
  ws.registerToolboxCategoryCallback('ZVARS', variables as any)
  for (const [t, label] of TYPES) ws.registerButtonCallback('new_' + t, () => Blockly.Variables.createVariableButtonHandler(ws, undefined, t) ?? label)
  return ws
}
export function loadState(ws: Blockly.WorkspaceSvg, s: BlocksState | undefined) {
  Blockly.Events.disable()
  try { Blockly.serialization.workspaces.load((s ?? {}) as Record<string, unknown>, ws, { recordUndo: false }) } finally { Blockly.Events.enable() }
  ws.clearUndo()
}
export const saveState = (ws: Blockly.WorkspaceSvg) => Blockly.serialization.workspaces.save(ws) as unknown as BlocksState
export { Blockly, shadowOf }
