/** Helpers for running as an app: inside the Android and iPhone/iPad shells, or installed from the browser. */
interface Shell { kept(): string; keep(json: string): void; save(name: string, base64: string): void }
export const shell = (globalThis as { zinoApp?: Shell }).zinoApp

/** The program around the page on a PC keeps everything itself. */
const pc = 'zinoPC' in globalThis
/** Lets the browser keep everything for playing offline. Does nothing inside Claude, in an app or on a plain http address. */
export function goOffline() {
  if (shell || pc || (globalThis as { claude?: unknown }).claude || !('serviceWorker' in navigator) || !globalThis.isSecureContext) return
  if (!document.querySelector('link[rel=manifest]')) document.head.append(Object.assign(document.createElement('link'), { rel: 'manifest', href: 'manifest.json' }))
  void navigator.serviceWorker.register('sw.js').catch(() => {})
}
