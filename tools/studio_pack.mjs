/** Puts the built pages behind the program, so the PC Studio is one file:
 *  node tools/studio_pack.mjs build/windows/zino_studio.exe "build/Zino Studio.exe" [WebView2Loader.dll] */
import { readdirSync, readFileSync, writeFileSync, chmodSync } from 'node:fs'
import { join } from 'node:path'
import { gzipSync } from 'node:zlib'

const [program, out, loader] = process.argv.slice(2), dist = 'studio/dist', list = [], parts = [readFileSync(program)]
const add = (name, data, gzip) => { const d = gzip ? gzipSync(data, { level: 9 }) : data; list.push([name, d.length, gzip ? 1 : 0]); parts.push(d) }
const files = readdirSync(dist, { recursive: true, withFileTypes: true }).filter((f) => f.isFile()).map((f) => join(f.parentPath, f.name).slice(dist.length + 1).replaceAll('\\', '/')).sort()
if (!files.includes('engine/zino.wasm')) throw new Error('Build the pages first: cd studio && npm run build')
for (const f of files) if (!/^(sw\.js|manifest\.json)$/.test(f)) add(f, readFileSync(join(dist, f)), f !== 'index.html')
if (loader) { add('WebView2Loader.dll', readFileSync(loader), false); add('WebView2-LICENSE.txt', readFileSync('engine/studio/WebView2-LICENSE.txt'), true) }
const index = Buffer.from(JSON.stringify(list)), end = Buffer.alloc(24)
end.write('ZINOPACK')
end.writeBigUInt64LE(BigInt(index.length), 8)
end.writeBigUInt64LE(BigInt(parts.slice(1).reduce((n, p) => n + p.length, 0) + index.length), 16)
writeFileSync(out, Buffer.concat([...parts, index, end]))
chmodSync(out, 0o755)
console.log(out, (Buffer.concat(parts).length / 1e6).toFixed(1), 'MB,', list.length, 'files')
