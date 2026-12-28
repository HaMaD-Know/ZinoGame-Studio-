import { useEffect, useRef } from 'react'
import { Compartment, EditorState } from '@codemirror/state'
import { drawSelection, dropCursor, EditorView, highlightActiveLine, highlightActiveLineGutter, hoverTooltip, keymap, lineNumbers } from '@codemirror/view'
import { defaultKeymap, history, historyKeymap, indentWithTab, redo, undo } from '@codemirror/commands'
import { bracketMatching, HighlightStyle, indentOnInput, indentUnit, syntaxHighlighting } from '@codemirror/language'
import { cpp } from '@codemirror/lang-cpp'
import { autocompletion, closeBrackets, closeBracketsKeymap, completionKeymap, snippetCompletion, type Completion, type CompletionContext } from '@codemirror/autocomplete'
import { lintGutter, setDiagnostics } from '@codemirror/lint'
import { highlightSelectionMatches, searchKeymap } from '@codemirror/search'
import { tags as t } from '@lezer/highlight'
import type { ApiFn, Problem } from '../types'
import { fileHistory } from './history'

const colours = HighlightStyle.define([
  { tag: [t.keyword, t.controlKeyword, t.modifier, t.definitionKeyword], color: '#ff9a6b' }, { tag: [t.typeName, t.standard(t.typeName)], color: '#7cc7ff' }, { tag: [t.string, t.special(t.string)], color: '#b9e08a' },
  { tag: [t.number, t.bool, t.null], color: '#ffd479' }, { tag: [t.comment, t.meta, t.processingInstruction], color: '#9a88a4' }, { tag: [t.function(t.variableName), t.function(t.propertyName)], color: '#ffe3cf' }, { tag: [t.operator, t.punctuation], color: '#cdbfd4' },
])
const look = EditorView.theme({
  '&': { height: '100%', backgroundColor: '#1d1622', color: '#f3ecf4', fontSize: '14px' }, '.cm-scroller': { fontFamily: 'ui-monospace, SFMono-Regular, Menlo, Consolas, monospace', lineHeight: '1.55' }, '.cm-gutters': { backgroundColor: '#1d1622', color: '#85728f', border: 'none' },
  '.cm-activeLine, .cm-activeLineGutter': { backgroundColor: '#2a203055' }, '.cm-content': { caretColor: '#ff8a4c', paddingBlock: '10px' }, '.cm-cursor': { borderLeftColor: '#ff8a4c', borderLeftWidth: '2px' }, '&.cm-focused .cm-selectionBackground, .cm-selectionBackground': { backgroundColor: '#5b4466 !important' },
  '.cm-tooltip': { backgroundColor: '#33273a', border: '1px solid #4b3b54', borderRadius: '8px', color: '#f3ecf4' }, '.cm-tooltip-autocomplete > ul > li': { padding: '5px 10px !important' }, '.cm-tooltip-autocomplete > ul > li[aria-selected]': { backgroundColor: '#ff6a2b', color: '#1d1118' }, '.cm-completionDetail': { opacity: 0.7, fontStyle: 'normal', marginLeft: '10px' },
  '.cm-panels': { backgroundColor: '#33273a', color: '#f3ecf4' }, '.cm-panel input, .cm-panel button': { font: 'inherit', background: '#1d1622', color: '#f3ecf4', border: '1px solid #4b3b54', borderRadius: '6px' }, '.cm-matchingBracket': { backgroundColor: '#5b4466 !important' },
}, { dark: true })

const EVENTS: [string, string, string][] = [
  ['void start()', 'void start() {\n  ${}\n}', 'Runs once at the start'], ['void update(float dt)', 'void update(float dt) {\n  ${}\n}', 'Runs every frame. dt is the time since the last one'],
  ['void onCollision(Object other)', 'void onCollision(Object other) {\n  ${}\n}', 'Something solid bumped into this'], ['void onTrigger(Object other)', 'void onTrigger(Object other) {\n  ${}\n}', 'Something entered this zone'], ['void onTriggerEnd(Object other)', 'void onTriggerEnd(Object other) {\n  ${}\n}', 'Something left this zone'],
  ['void onClick()', 'void onClick() {\n  ${}\n}', 'Clicked or tapped'], ['void onKey(string key)', 'void onKey(string key) {\n  if (key == "${space}") {\n    ${}\n  }\n}', 'A key was pressed'], ['void onMessage(string message)', 'void onMessage(string message) {\n  if (message == "${go}") {\n    ${}\n  }\n}', 'Another script sent a message'],
  ['void onButton(string name)', 'void onButton(string name) {\n  if (name == "${Play}") {\n    ${}\n  }\n}', 'A button of the UI tab was clicked'], ['void onChange(string name, float value)', 'void onChange(string name, float value) {\n  if (name == "${Volume}") {\n    ${}\n  }\n}', 'A slider or switch was moved'], ['void onScreen(string name)', 'void onScreen(string name) {\n  if (name == "${Pause}") {\n    ${}\n  }\n}', 'A screen opened'],
  ['for', 'for (int ${i} = 0; ${i} < ${10}; ${i}++) {\n  ${}\n}', 'Repeat a number of times'], ['while', 'while (${true}) {\n  ${}\n  nextFrame();\n}', 'Repeat while something is true'], ['if', 'if (${condition}) {\n  ${}\n}', 'Do something only sometimes'], ['struct', 'struct ${Name} {\n  ${}\n};', 'Your own type'],
]
const WORDS = ['int', 'float', 'bool', 'string', 'vec3', 'vector', 'Object', 'auto', 'const', 'return', 'else', 'break', 'continue', 'true', 'false', 'nullptr', 'self', 'switch', 'case', 'default', 'do', 'void']
function completions(api: ApiFn[]) {
  const make = (f: ApiFn): Completion => {
    const args = /\((.*)\)/.exec(f.decl)?.[1] ?? '', needed = args.split(/,\s*/).filter((a) => a && !a.includes('=')).map((a) => a.split(' ').pop()!)
    return snippetCompletion(`${f.name}(${needed.map((a) => '${' + a + '}').join(', ')})`, { label: f.name, detail: '(' + args + ')', info: `${f.decl}\n${f.doc}`, type: f.method ? 'method' : 'function' })
  }
  const one = new Map<string, Completion>()
  for (const f of api) if (!one.has(f.name)) one.set(f.name, make(f))
  const methods = api.filter((f) => f.method).map((f) => one.get(f.name)!).filter((c, i, a) => a.indexOf(c) === i)
  const members: Completion[] = [...methods, ...['x', 'y', 'z'].map((l) => ({ label: l, type: 'property', detail: 'vec3' })), ...['size()', 'push_back()', 'pop_back()', 'clear()', 'length()', 'substr()', 'find()', 'contains()', 'upper()', 'lower()', 'sort()', 'shuffle()', 'removeAt()', 'insertAt()', 'indexOf()'].map((l) => ({ label: l, type: 'method', detail: 'string, vector' }))]
  const all: Completion[] = [...EVENTS.map(([label, s, info]) => snippetCompletion(s, { label, info, type: 'keyword', boost: 2 })), ...one.values(), ...WORDS.map((label) => ({ label, type: 'keyword' }))]
  return (c: CompletionContext) => {
    const w = c.matchBefore(/[\w]*/)
    if (!w || (w.from === w.to && !c.explicit && c.state.sliceDoc(w.from - 1, w.from) !== '.')) return null
    const line = c.state.doc.lineAt(c.pos), before = line.text.slice(0, c.pos - line.from)
    if (/^[^"]*("[^"]*"[^"]*)*\/\//.test(before) || (before.split('"').length - 1) % 2) return null
    const dot = c.state.sliceDoc(w.from - 1, w.from) === '.' && !/\d\.$/.test(c.state.sliceDoc(w.from - 2, w.from))
    const locals = dot ? [] : [...new Set([...c.state.doc.toString().matchAll(/\b(?:int|float|bool|string|vec3|Object|auto|void|vector<\w+>)\s+([a-zA-Z_]\w*)/g)].map((m) => m[1]))].filter((n) => !one.has(n)).map((label): Completion => ({ label, type: 'variable', boost: 3 }))
    return { from: w.from, options: dot ? members : [...locals, ...all], validFor: /^\w*$/ }
  }
}
const docs = (api: ApiFn[]) => hoverTooltip((view, pos) => {
  const w = view.state.wordAt(pos), hits = w && api.filter((f) => f.name === view.state.sliceDoc(w.from, w.to))
  if (!w || !hits?.length) return null
  return { pos: w.from, end: w.to, create: () => { const dom = document.createElement('div'); dom.className = 'doc-tip'; for (const h of hits.slice(0, 2)) { const a = document.createElement('code'), p = document.createElement('p'); a.textContent = h.decl; p.textContent = h.doc; dom.append(a, p) } return { dom } } }
})

export function CodeEditor({ value, onChange, problems, api = [], jump, readOnly }: { value: string; onChange?: (s: string) => void; problems?: Problem[]; api?: ApiFn[]; jump?: { line: number; n: number } | null; readOnly?: boolean }) {
  const div = useRef<HTMLDivElement>(null), view = useRef<EditorView>(null), change = useRef(onChange), extra = useRef(new Compartment())
  change.current = onChange
  useEffect(() => {
    const v = (view.current = new EditorView({
      parent: div.current!,
      state: EditorState.create({
        doc: value,
        extensions: [
          lineNumbers(), highlightActiveLineGutter(), history(), drawSelection(), dropCursor(), indentUnit.of('  '), EditorState.tabSize.of(2), indentOnInput(), bracketMatching(), closeBrackets(), highlightActiveLine(), highlightSelectionMatches(), lintGutter(),
          keymap.of([...closeBracketsKeymap, ...completionKeymap, ...defaultKeymap, ...searchKeymap, ...historyKeymap, indentWithTab]), cpp(), syntaxHighlighting(colours), look, extra.current.of([]), EditorState.readOnly.of(!!readOnly), EditorView.contentAttributes.of({ autocapitalize: 'off', autocorrect: 'off', spellcheck: 'false' }),
          EditorView.updateListener.of((u) => { if (u.docChanged && !u.transactions.some((k) => k.isUserEvent('external'))) change.current?.(u.state.doc.toString()) }),
        ],
      }),
    }))
    if (!readOnly) { fileHistory.undo = () => undo(v); fileHistory.redo = () => redo(v) }
    return () => { if (!readOnly) fileHistory.undo = fileHistory.redo = undefined; v.destroy() }
  }, [])
  useEffect(() => { view.current!.dispatch({ effects: extra.current.reconfigure(readOnly ? [] : [autocompletion({ override: [completions(api)], icons: false }), docs(api)]) }) }, [api, readOnly])
  useEffect(() => { const v = view.current!; if (v.state.doc.toString() !== value) v.dispatch({ changes: { from: 0, to: v.state.doc.length, insert: value }, userEvent: 'external' }) }, [value])
  useEffect(() => {
    const v = view.current!, d = v.state.doc
    v.dispatch(setDiagnostics(v.state, (problems ?? []).map((p) => { const l = d.line(Math.max(1, Math.min(d.lines, p.line))), from = Math.min(l.to, l.from + Math.max(0, p.col - 1)); return { from, to: Math.max(from, Math.min(l.to, v.state.wordAt(from)?.to ?? l.to)), severity: 'error' as const, message: p.text } })))
  }, [problems, value])
  useEffect(() => { if (!jump) return; const v = view.current!, l = v.state.doc.line(Math.max(1, Math.min(v.state.doc.lines, jump.line))); v.dispatch({ selection: { anchor: l.from }, effects: EditorView.scrollIntoView(l.from, { y: 'center' }) }); v.focus() }, [jump])
  return <div className="cm-host" ref={div} />
}
