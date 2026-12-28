/** Writes the Studio itself as projects for Android Studio and Xcode. Run with: npm run app -- com.yourname.studio [folder] */
import { mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs'
import { dirname, join } from 'node:path'
import { createRequire } from 'node:module'
import { appFiles, type FileSet } from './src/apps.ts'

const here = import.meta.dirname, [id = 'com.mygames.zinostudio', to = join(here, '../build/studio-app')] = process.argv.slice(2)
const all = (dir: string): FileSet => Object.fromEntries(readdirSync(dir, { recursive: true, withFileTypes: true }).filter((f) => f.isFile()).map((f) => join(f.parentPath, f.name)).map((f) => [f.slice(dir.length + 1), readFileSync(f)]))
const { chromium } = createRequire(import.meta.url)('playwright')
const browser = await chromium.launch(), svg = readFileSync(join(here, 'public/icon.svg'), 'utf8').replace(/rx="15"/, '')
const icon = async (n: number) => { const p = await browser.newPage({ viewport: { width: n, height: n } }); await p.setContent(`<style>*{margin:0}svg{display:block;width:${n}px}</style>${svg}`); return new Uint8Array(await p.screenshot()) }
const text = new TextDecoder(), templates = Object.fromEntries(Object.entries(all(join(here, 'src/app'))).map(([k, v]) => [k, text.decode(v)]))
const files = appFiles(templates, all(join(here, 'dist')), { app: await icon(1024), front: await icon(432) }, { name: 'Zino Studio', id, version: '1.0', build: 1, orientation: 'any' })
await browser.close()
for (const [k, v] of Object.entries(files)) { mkdirSync(dirname(join(to, k)), { recursive: true }); writeFileSync(join(to, k), v) }
console.log(`${Object.keys(files).length} files in ${to}`)
