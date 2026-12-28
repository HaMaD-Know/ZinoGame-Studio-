import { defineConfig } from 'vite'
import react from '@vitejs/plugin-react'
import { readdirSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { offlineFiles } from './src/apps.ts'

/** Makes the built Studio installable, and lets it start without internet. */
const offline = () => ({
  name: 'offline',
  closeBundle() {
    const dist = join(import.meta.dirname, 'dist'), files = readdirSync(dist, { recursive: true, withFileTypes: true }).filter((f) => f.isFile()).map((f) => join(f.parentPath, f.name).slice(dist.length + 1)).filter((f) => !/^(index\.html|sw\.js|manifest\.json)$/.test(f))
    for (const [k, v] of Object.entries(offlineFiles(files, 'Zino Studio', Date.now().toString(36)))) writeFileSync(join(dist, k), v)
  },
})

// `vite build --mode player` makes the small script that exported games use; the normal build is the Studio.
export default defineConfig(({ mode }) => mode === 'player'
  ? { publicDir: false, build: { outDir: 'public/player', emptyOutDir: false, lib: { entry: 'src/player.ts', formats: ['iife'], name: 'zinoPlayer', fileName: () => 'player.js' } } }
  : mode === 'service' ? { publicDir: false, build: { outDir: '../service', emptyOutDir: false, minify: false, target: 'es2022', lib: { entry: '../service/worker.ts', formats: ['es'], fileName: () => 'worker.js' } } }
  : { base: './', plugins: [react(), offline()], build: { target: 'es2022', chunkSizeWarningLimit: 2500 }, server: { port: 5180 }, test: { include: ['test/**/*.test.ts'] } })
