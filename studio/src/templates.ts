/** The app projects in src/app, as text. */
const raw = import.meta.glob(['./app/**/*', './app/**/.*'], { query: '?raw', import: 'default', eager: true }) as Record<string, string>
export const TEMPLATES = Object.fromEntries(Object.entries(raw).map(([k, v]) => [k.slice('./app/'.length), v]))
