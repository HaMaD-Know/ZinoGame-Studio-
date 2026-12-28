import { useEffect, useState } from 'react'
import { addScript, edit, editObjects, editScript, host, removeScript, sceneOf, uid, useStudio } from '../store'
import type { ApiFn, Problem, Script, ShaderDoc } from '../types'
import { BlocksEditor } from './BlocksEditor'
import { CodeEditor } from './CodeEditor'
import { ask, confirm } from './Dialogs'
import { Icon } from './Icon'

const SHADER = `// Colours one point of the surface. Change any of:
//   s.color, s.metallic, s.roughness, s.emissive, s.opacity, s.normal
// You can read: i.worldPos, i.localPos, i.normal, i.viewDir, i.uv, i.time, i.params
void surface(SurfaceIn i, inout Surface s) {
  float stripes = smoothstep(0.45, 0.55, fract(i.localPos.y * 4.0 + i.time * 0.4));
  s.color = mix(vec3(0.05, 0.02, 0.09), vec3(1.0, 0.35, 0.12), stripes);
  float rim = pow(1.0 - max(dot(i.normal, i.viewDir), 0.0), 3.0);
  s.emissive = s.color * stripes * 1.5 + vec3(0.3, 0.6, 1.0) * rim;
  s.roughness = 0.35;
}
`
export function addShader() { const id = uid(); edit('', (p) => ({ ...p, shaders: [...p.shaders, { id, name: `Shader ${p.shaders.length + 1}`, code: SHADER }] }), { view: 'code', file: id, panel: 'code' }) }

export function Files() {
  const { scripts, shaders } = useStudio((s) => s.project), file = useStudio((s) => s.file), problems = useStudio((s) => s.problems)
  const row = (f: Script | ShaderDoc, icon: string) => <li key={f.id} className={file === f.id ? 'on' : ''}><button className="name" aria-pressed={file === f.id} onClick={() => useStudio.setState({ file: f.id })}><Icon name={icon} size={17} /><span>{f.name}</span>{problems[f.id]?.length ? <i title="Has a mistake" /> : null}</button></li>
  return (
    <section className="objects">
      <h3>Scripts</h3>
      <ul className="fit">{scripts.map((s) => row(s, s.mode === 'blocks' ? 'blocks' : 'code'))}</ul>
      <div className="row wrap"><button onClick={() => addScript('blocks')}><Icon name="blocks" size={17} />New blocks</button><button onClick={() => addScript('cpp')}><Icon name="code" size={17} />New C++</button></div>
      <h3>Shaders</h3>
      <ul className="fit">{shaders.map((s) => row(s, 'shader'))}</ul>
      <div className="row"><button onClick={addShader}><Icon name="shader" size={17} />New shader</button></div>
    </section>
  )
}

export function FileEditor() {
  const p = useStudio((s) => s.project), file = useStudio((s) => s.file), jump = useStudio((s) => s.jump), api = useStudio((s) => s.api), problems = useStudio((s) => s.problems)
  const script = p.scripts.find((s) => s.id === file), shader = p.shaders.find((s) => s.id === file)
  const code = script?.code
  useEffect(() => {  // look for mistakes shortly after typing stops
    if (code === undefined || !script) return
    const id = script.id, t = setTimeout(() => { const list = host?.command<Problem[]>('check', { code }) ?? []; useStudio.setState((s) => (JSON.stringify(s.problems[id] ?? []) === JSON.stringify(list) ? s : { problems: { ...s.problems, [id]: list } })) }, 350)
    return () => clearTimeout(t)
  }, [code, script?.id])
  if (!script && !shader) return <div className="file empty"><Icon name="blocks" size={44} /><h2>Make things happen</h2><p>Snap blocks together or write C++. Both do the same things, and blocks can turn into C++ whenever you like.</p><div className="row"><button className="main" onClick={() => addScript('blocks', 'Script', useStudio.getState().selected)}>Start with blocks</button><button onClick={() => addScript('cpp', 'Script', useStudio.getState().selected)}>Start with C++</button></div></div>
  const doc = (script ?? shader)!, errors = problems[doc.id]
  const rename = async () => { const n = await ask('Name', doc.name, 'Rename'); if (n) edit('', (q) => ({ ...q, scripts: q.scripts.map((s) => (s.id === doc.id ? { ...s, name: n } : s)), shaders: q.shaders.map((s) => (s.id === doc.id ? { ...s, name: n } : s)) })) }
  const toCpp = async () => { if (await confirm('Turn these blocks into C++?', 'Turn into C++', 'You keep everything the script does, and edit it as text from now on. Undo in the World view brings the blocks back.')) editScript(doc.id, { mode: 'cpp', blocks: undefined }, '') }
  return (
    <div className="file">
      <header>
        <button className="link" title="Rename" onClick={() => void rename()}><b>{doc.name}</b></button>
        {script ? <Users script={script} /> : <ShaderUsers id={doc.id} />}
        <span className="gap" />
        {script?.mode === 'blocks' && <button onClick={() => void toCpp()}><Icon name="code" size={17} />Turn into C++</button>}
        <button aria-label="Delete this file" title="Delete" onClick={async () => { if (await confirm(`Delete ${doc.name}?`, 'Delete', 'Objects that use it lose it. Undo in the World view brings it back.')) removeScript(doc.id) }}><Icon name="trash" size={18} /></button>
      </header>
      {script?.mode === 'blocks' && <BlocksEditor script={script} />}
      {script?.mode === 'cpp' && <CodeEditor key={script.id} value={script.code} api={api} problems={errors} jump={jump?.file === script.id ? jump : null} onChange={(c) => editScript(script.id, { code: c })} />}
      {shader && <ShaderEditor key={shader.id} shader={shader} />}
      {!!errors?.length && <p className="mistake" role="status"><b>Line {errors[0].line}</b> {errors[0].text}{errors.length > 1 && ` (and ${errors.length - 1} more)`}</p>}
    </div>
  )
}
function Users({ script }: { script: Script }) {
  const objects = useStudio((s) => sceneOf(s).objects), on = objects.filter((o) => o.scripts?.includes(script.id))
  return <select id="script-users" aria-label="Objects with this script" value="" onChange={(e) => { const id = +e.target.value; editObjects('', (o) => (o.id === id ? { ...o, scripts: o.scripts?.includes(script.id) ? o.scripts.filter((k) => k !== script.id) : [...(o.scripts ?? []), script.id] } : o)) }}><option value="">{on.length ? `On ${on.slice(0, 2).map((o) => o.name).join(', ')}${on.length > 2 ? ` and ${on.length - 2} more` : ''}` : 'Not on any object yet'}</option>{objects.map((o) => <option key={o.id} value={o.id}>{o.scripts?.includes(script.id) ? '✓ ' : ''}{o.name}</option>)}</select>
}
function ShaderUsers({ id }: { id: string }) {
  const selected = useStudio((s) => s.selected), on = useStudio((s) => sceneOf(s).objects.filter((o) => o.mat?.shader === id).length)
  return <>{selected.length > 0 && <button onClick={() => editObjects('', (o) => (selected.includes(o.id) ? { ...o, mat: { ...o.mat, shader: id } } : o))}>Use on selected</button>}<span className="note">{on ? `Used by ${on} object${on > 1 ? 's' : ''}` : 'Not used yet'}</span></>
}
function ShaderEditor({ shader }: { shader: ShaderDoc }) {
  const [code, setCode] = useState(shader.code), [error, setError] = useState('')
  useEffect(() => {
    if (code === shader.code) return
    const t = setTimeout(() => {
      const r = host?.command<{ ok: boolean; error: string }>('shader', { code })
      setError(r?.ok ? '' : r?.error ?? '')
      if (r?.ok) edit('shader' + shader.id, (p) => ({ ...p, shaders: p.shaders.map((s) => (s.id === shader.id ? { ...s, code } : s)) }))
    }, 500)
    return () => clearTimeout(t)
  }, [code])
  return <><CodeEditor value={code} onChange={setCode} />{error && <p className="mistake" role="status">{error.split('\n').slice(0, 3).join('\n')}</p>}</>
}

/** Beside the editor: the C++ that blocks turn into, or the list of everything scripts can do. */
const SHADER_HELP: ApiFn[] = ([
  ['vec3 s.color', 'Colour of the surface', 'Change these'], ['float s.metallic', '0 plastic or stone, 1 metal', 'Change these'], ['float s.roughness', '0 mirror, 1 matt', 'Change these'],
  ['vec3 s.emissive', 'Light it gives off. Values above 1 glow', 'Change these'], ['float s.opacity', '0 see-through, 1 solid', 'Change these'], ['vec3 s.normal', 'Direction the surface faces, for bumps', 'Change these'], ['float s.ao', 'Darkness in corners, 1 for none', 'Change these'],
  ['vec3 i.worldPos', 'Position in the scene', 'Read these'], ['vec3 i.localPos', 'Position inside the object, moves with it', 'Read these'], ['vec3 i.normal', 'Direction the surface faces', 'Read these'], ['vec3 i.viewDir', 'Direction to the camera', 'Read these'],
  ['vec2 i.uv', 'Texture position from 0 to 1', 'Read these'], ['vec4 i.vertexColor', 'Colour stored in the model', 'Read these'], ['float i.time', 'Seconds since the start', 'Read these'],
  ['float vnoise(vec3 p)', 'Soft random pattern', 'Handy'], ['float fbm(vec3 p)', 'Cloudy pattern from several noises', 'Handy'], ['vec3 mix(vec3 a, vec3 b, float t)', 'Blends from a to b', 'Handy'], ['float smoothstep(float a, float b, float x)', 'Soft step from 0 to 1', 'Handy'],
] as const).map(([decl, doc, group]) => ({ name: decl.split(' ')[1].split('(')[0], decl, doc, group }) as ApiFn)
export function Side() {
  const script = useStudio((s) => s.project.scripts.find((k) => k.id === s.file)), shader = useStudio((s) => s.project.shaders.some((k) => k.id === s.file)), all = useStudio((s) => s.api), api = shader ? SHADER_HELP : all, [tab, setTab] = useState<'cpp' | 'ref'>('cpp'), [q, setQ] = useState('')
  const show = script?.mode === 'blocks' ? tab : 'ref'
  const hits = api.filter((f) => !q || (f.name + ' ' + f.doc + ' ' + f.group).toLowerCase().includes(q.toLowerCase())), groups = [...new Set(hits.map((f) => f.group))]
  return (
    <section className="side">
      {script?.mode === 'blocks' ? <div className="seg" role="group"><button aria-pressed={show === 'cpp'} onClick={() => setTab('cpp')}>Its C++</button><button aria-pressed={show === 'ref'} onClick={() => setTab('ref')}>Reference</button></div> : null}
      {show === 'cpp' ? <CodeEditor key={script!.id} value={script!.code} readOnly /> : (
        <>
          <label className="find"><Icon name="search" size={16} /><input id="find-function" placeholder={shader ? 'Search shader words' : 'Search functions'} value={q} onChange={(e) => setQ(e.target.value)} /></label>
          <div className="scroll ref">{groups.map((g) => <div key={g}><h3>{g}</h3><dl>{hits.filter((f) => f.group === g).map((f, i) => <div key={i}><dt>{f.decl}</dt><dd>{f.doc}</dd></div>)}</dl></div>)}</div>
        </>
      )}
    </section>
  )
}
