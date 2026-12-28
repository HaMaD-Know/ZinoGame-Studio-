import { useEffect, useRef } from 'react'
import { generate, type BlocksState } from '../blocks/gen.ts'
import { Blockly, context, inject, loadState, saveState, setAsk } from '../blocks/workspace'
import { editScript, scene, useStudio } from '../store'
import type { Script } from '../types'
import { ask } from './Dialogs'
import { fileHistory } from './history'

export function BlocksEditor({ script }: { script: Script }) {
  const div = useRef<HTMLDivElement>(null), ws = useRef<Blockly.WorkspaceSvg>(null), mine = useRef<unknown>(null), id = useRef(script.id)
  const problems = useStudio((s) => s.problems[script.id])
  const jump = useStudio((s) => s.jump)
  useEffect(() => {
    context.objects = () => [...new Set(scene().objects.map((o) => o.name))]
    context.scenes = () => useStudio.getState().project.scenes.map((s) => s.name)
    context.anims = () => { const p = useStudio.getState().project; return [...p.scenes.flatMap((s) => s.objects.flatMap((o) => o.clips?.map((c) => c.name) ?? [])), ...p.assets.flatMap((a) => a.anims ?? [])] }
    const screens = () => useStudio.getState().project.screens ?? []
    context.screens = () => screens().map((s) => s.name)
    context.items = (types) => screens().flatMap((s) => s.items.filter((i) => !types || types.includes(i.type)).map((i) => i.name))
    context.pictures = () => useStudio.getState().project.assets.filter((a) => a.type === 'image').map((a) => a.name)
    context.sounds = () => useStudio.getState().project.assets.filter((a) => a.type === 'sound').map((a) => a.name)
    setAsk((q, v) => ask(q, v))
    const w = (ws.current = inject(div.current!))
    w.addChangeListener((e) => {
      if (e.isUiEvent || w.isDragging()) { if (e.type !== Blockly.Events.BLOCK_DRAG || (e as Blockly.Events.BlockDrag).isStart) return }
      const state = saveState(w)
      mine.current = state
      const code = generate(state).code
      editScript(id.current, { blocks: state, code })
    })
    const see = new ResizeObserver(() => Blockly.svgResize(w))
    see.observe(div.current!)
    fileHistory.undo = () => w.undo(false)
    fileHistory.redo = () => w.undo(true)
    return () => { see.disconnect(); fileHistory.undo = fileHistory.redo = undefined; Blockly.DropDownDiv.hideWithoutAnimation(); Blockly.WidgetDiv.hide(); w.dispose() }
  }, [])
  useEffect(() => {
    if (script.blocks === mine.current && id.current === script.id) return
    const fresh = id.current !== script.id || mine.current === null
    id.current = script.id
    mine.current = script.blocks
    loadState(ws.current!, script.blocks as BlocksState)
    if (fresh) setTimeout(() => { const w = ws.current; if (w?.getMetrics() && w.getTopBlocks().length) { const m = w.getMetricsManager().getContentMetrics(true); w.scroll(28 - m.left * w.scale, 28 - m.top * w.scale) } }, 0)
  }, [script.id, script.blocks])
  useEffect(() => {
    const w = ws.current!
    for (const b of w.getAllBlocks(false)) b.setWarningText(null)
    const lines = problems?.length ? generate(script.blocks as BlocksState).lines : []
    for (const p of problems ?? []) w.getBlockById(lines[p.line - 1] ?? '')?.setWarningText(p.text)
  }, [problems, script.blocks])
  useEffect(() => {
    if (jump?.file !== script.id) return
    const b = generate(script.blocks as BlocksState).lines[jump.line - 1]
    if (b) { ws.current!.centerOnBlock(b); ws.current!.getBlockById(b)?.select() }
  }, [jump])
  return <div className="blocks" ref={div} />
}
