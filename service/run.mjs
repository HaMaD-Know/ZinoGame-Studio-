// Runs the challenge server on this computer:  ADMIN_KEY=something-long node service/run.mjs [port] [database file]
import { createServer } from 'node:http'
import { DatabaseSync } from 'node:sqlite'
import worker from './worker.js'

const port = Number(process.argv[2] ?? 8787), db = new DatabaseSync(process.argv[3] ?? 'challenge.db')
const statement = (sql, v = []) => ({
  bind: (...more) => statement(sql, more),
  first: async () => db.prepare(sql).get(...v) ?? null,
  all: async () => ({ results: db.prepare(sql).all(...v) }),
  run: async () => db.prepare(sql).run(...v),
})
const env = { DB: { prepare: statement }, ADMIN_KEY: process.env.ADMIN_KEY, CHALLENGE: process.env.CHALLENGE }
createServer(async (q, a) => {
  const parts = []
  let size = 0
  for await (const p of q) { if ((size += p.length) > 300000) { a.writeHead(413).end(); return } parts.push(p) }
  const r = await worker.fetch(new Request('http://localhost' + q.url, { method: q.method, headers: { 'cf-connecting-ip': q.socket.remoteAddress ?? '' }, ...(q.method === 'POST' && { body: Buffer.concat(parts) }) }), env)
  a.writeHead(r.status, Object.fromEntries(r.headers)).end(await r.text())
}).listen(port, () => console.log(`Challenge server on http://localhost:${port}`))
