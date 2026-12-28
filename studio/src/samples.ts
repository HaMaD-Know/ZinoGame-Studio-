/** The finished games on the start screen, and what "New game" begins with. Their files come from games/build.ts and
 *  travel as .json, because some web hosts refuse file types they don't know. */
import type { Project } from './types'
import { checkProject } from './files'

export const SAMPLES = [
  { id: 'rush', name: '800 Rush', about: 'Arcade racing: three tracks, a cup and a garage. C++' },
  { id: 'island', name: 'Coin Island', about: 'Explore, jump and collect. All blocks' },
  { id: 'racer', name: 'Dune Racer', about: 'Two laps against three rivals. C++' },
  { id: 'playground', name: 'Crash Lab', about: 'Throw balls, topple everything. C++' },
  { id: 'obby', name: 'Neon Climb', about: 'Night obstacle course. Blocks and a shader' },
]
export async function sample(id: string): Promise<Project> {
  const r = await fetch(`games/${id}.json`)
  if (!r.ok) throw new Error('The game file could not be loaded')
  return checkProject(await r.json())
}
