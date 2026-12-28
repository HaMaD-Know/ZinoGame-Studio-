import { defineConfig } from 'vite'
import react from '@vitejs/plugin-react'

// `vite build --mode player` makes the small script that exported games use; the normal build is the Studio.
export default defineConfig(({ mode }) => mode === 'player'
  ? { publicDir: false, build: { outDir: 'public/player', emptyOutDir: false, lib: { entry: 'src/player.ts', formats: ['iife'], name: 'zinoPlayer', fileName: () => 'player.js' } } }
  : { base: './', plugins: [react()], build: { target: 'es2022', chunkSizeWarningLimit: 2500 }, server: { port: 5180 }, test: { include: ['test/**/*.test.ts'] } })
