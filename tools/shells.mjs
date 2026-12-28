/** Packs the ready-made programs that the Studio turns into games:  node tools/shells.mjs windows build/windows/zino_player.exe
 *  They are written as JSON with the compressed program as text, because some hosts refuse to serve programs. */
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { gzipSync } from 'node:zlib'

const [what, file] = process.argv.slice(2), data = readFileSync(file), out = { data: gzipSync(data, { level: 9 }).toString('base64') }
const one = (b, name) => { const at = data.indexOf(b); if (at < 0 || data.indexOf(b, at + 1) >= 0) throw new Error(`${name} has to be there exactly once`); return at }
if (what === 'windows') {
  out.icons = [16, 32, 48, 256].map((size) => ({ size, at: one(Buffer.from('ZINOICON' + String(size).padStart(8, '0')), 'icon ' + size) }))
  out.names = ['A', 'B'].map((n) => one(Buffer.from(`ZINO-NAME-${n}`, 'utf16le'), 'name ' + n))
  out.nameLength = 64
  out.version = one(Buffer.from([0xbd, 0x04, 0xef, 0xfe]), 'version') + 8
}
mkdirSync('studio/public/shells', { recursive: true })
writeFileSync(`studio/public/shells/${what}.json`, JSON.stringify(out))
console.log(what, (data.length / 1e6).toFixed(1), 'MB program,', (out.data.length / 1e6).toFixed(1), 'MB packed')
