/** Writes the sample games to ../games/*.zino. Run with: npm run games (needs the desktop build, which knows how high the ground is). */
import { execFileSync } from 'node:child_process'
import { mkdirSync, writeFileSync } from 'node:fs'
import { dirname, join } from 'node:path'
import { fileURLToPath } from 'node:url'
import { blockScript, SCRIPTS, type NewObj } from '../src/catalog.ts'
import { mk, program } from '../src/blocks/make.ts'
import type { Project, Script, V3 } from '../src/types.ts'
import { withScreens } from '../src/ready.ts'
import { rush } from './rush/build.ts'

const root = join(dirname(fileURLToPath(import.meta.url)), '../..'), player = join(root, 'build/native/zino_player')
class Game {
  objects: any[] = []
  scripts: Script[] = []
  screens: Project['screens']
  name: string
  env: object
  settings: Project['settings']
  constructor(name: string, env: object, settings: Project['settings'] = {}) { this.name = name; this.env = env; this.settings = settings }
  /** Adds an object. `ground` puts it that far above the terrain. */
  add(name: string, o: NewObj & { ground?: number }, pos: V3 = [0, 0, 0], ...scripts: string[]) {
    const id = this.objects.length + 1
    this.objects.push({ id, name, pos, ...o, ...(scripts.length && { scripts: scripts.map((s) => this.scripts.find((k) => k.name === s)!.id) }) })
    return id
  }
  blocks(name: string, make = SCRIPTS[name]) { this.scripts.push(blockScript('s' + (this.scripts.length + 1), name, make())) }
  cpp(name: string, code: string) { this.scripts.push({ id: 's' + (this.scripts.length + 1), name, mode: 'cpp', code: '#include "zino.h"\n' + code }) }
  write(file: string, shaders: Project['shaders'] = []) {
    const p: Project = { name: this.name, startScene: 'main', scenes: [{ id: 'main', name: 'Main', env: this.env as Record<string, unknown>, objects: this.objects }], scripts: this.scripts, assets: [], shaders, settings: this.settings, ...(this.screens && { screens: this.screens }) }
    mkdirSync(join(root, 'games'), { recursive: true })
    const to = join(root, 'games', file + '.zino'), low = this.objects.filter((o) => o.ground !== undefined)
    writeFileSync(to, JSON.stringify(p))
    if (low.length) {
      const h = execFileSync(player, ['--ground', to], { input: low.map((o) => `${o.pos[0]} ${o.pos[2]}`).join('\n') }).toString().trim().split('\n').map(Number)
      low.forEach((o, i) => { o.pos = [o.pos[0], +(h[i] + o.ground).toFixed(2), o.pos[2]]; delete o.ground })
    }
    writeFileSync(to, JSON.stringify(p, null, 1))
    console.log(file, this.objects.length, 'objects')
  }
}
const ring = (n: number, r: number, f: (x: number, z: number, i: number, a: number) => void, r2 = r) => { for (let i = 0; i < n; i++) { const a = (i / n) * Math.PI * 2; f(+(Math.sin(a) * r).toFixed(2), +(-Math.cos(a) * r2).toFixed(2), i, (-a * 180) / Math.PI) } }
const coin = { shape: 'coin', tag: 'coin', scale: [0.8, 0.8, 0.8] as V3, mat: { color: '#ffc02e', metallic: 0.85, roughness: 0.28, glow: 0.3, emissive: '#ff9d00' }, body: { type: 'static', sensor: true } }
const orange = { shape: 'bot', mat: { color: '#ff6a2b' }, player: { view: 'third' } }

// ------------------------------------------------------------------ what "New game" starts with
{
  const g = new Game('My game', { time: 9.5, clouds: 0.45 })
  g.blocks('Coin')
  g.add('Ground', { terrain: { style: 'hills', size: 200, height: 12, seed: 5, flat: 16 } })
  g.add('Player', { ...orange, ground: 0.1 }, [0, 0, 4])
  ring(5, 5, (x, z, i) => g.add(i ? `Coin ${i + 1}` : 'Coin', { ...coin, ground: 1 }, [x, 0, z - 4], 'Coin'))
  g.add('Trees', { scatter: { kind: 'trees', count: 70, radius: 80, seed: 2, clear: 18 } })
  g.add('Flowers', { scatter: { kind: 'flowers', count: 140, radius: 40, seed: 3 } })
  g.write('starter')
}

// ------------------------------------------------------------------ Coin Island: all blocks
{
  const g = new Game('Coin Island', { time: 9.2, clouds: 0.45, wind: 0.5 }, { music: 'adventure', musicVolume: 0.35 })
  g.blocks('Coin', () => program(
    [mk('on_update'), mk('turn', { a: mk('arith', { a: 120, op: '×', b: mk('dt') }) })],
    [mk('on_touch'), mk('add_score', { n: 1 }), mk('play_sound', { s: 'coin' }), mk('burst', { p: 'sparkle', v: mk('position') }), mk('broadcast', { m: 'coin' }), mk('destroy')]))
  g.blocks('Rules', () => program(
    [mk('on_start'), mk('message', { t: 'Find all 15 coins!', s: 3 }), mk('label', { n: 'Coins', v: '0 / 15' })],
    [mk('on_message', { m: 'coin' }), mk('label', { n: 'Coins', v: mk('join', { a: mk('score'), b: ' / 15' }) }),
      mk('if', { c: mk('compare', { a: mk('score'), op: '=', b: 15 }), body: [mk('play_sound', { s: 'win' }), mk('burst', { p: 'fireworks', v: mk('vec_add', { a: mk('position', { o: 'player' }), b: [0, 4, 0] }) }), mk('win', { t: 'You found them all!' })] })],
    [mk('on_every', { t: 60 }), mk('set_time', { h: mk('arith', { a: mk('time_of_day'), op: '+', b: 0.5 }) })]))
  g.blocks('Guide', () => program(
    [mk('on_start'), mk('forever', { body: [mk('if', { c: mk('compare', { a: mk('distance'), op: '<', b: 6 }), body: [mk('look_at'), mk('play_anim', { a: 'wave' }), mk('say', { t: 'The glowing pads throw you up to the floating rocks!', s: 4 }), mk('wait', { t: 6 })] })] })]))
  g.blocks('Jump pad', () => program([mk('on_touch', { who: 'anything' }), mk('jump', { o: 'other', h: 9 }), mk('play_sound', { s: 'jump' }), mk('burst', { p: 'puff', v: mk('position') })]))
  g.blocks('Crab', () => program(
    [mk('on_start'), mk('var_set_obj', { v: 'home', x: mk('create', { s: 'cube', p: mk('position') }) }), mk('hide', { o: mk('var_obj', { v: 'home' }) }), mk('forever', { body: [
      mk('if_else', { c: mk('logic', { a: mk('compare', { a: mk('distance'), op: '<', b: 9 }), op: 'and', b: mk('compare', { a: mk('distance', { a: mk('var_obj', { v: 'home' }) }), op: '<', b: 14 }) }),
        body: [mk('look_at'), mk('move_toward', { d: 0.055 })],
        other: [mk('if', { c: mk('compare', { a: mk('distance', { o: mk('var_obj', { v: 'home' }) }), op: '>', b: 0.5 }), body: [mk('look_at', { t: mk('var_obj', { v: 'home' }) }), mk('move_toward', { t: mk('var_obj', { v: 'home' }), d: 0.03 })] })] })] })],
    [mk('on_touch'), mk('play_sound', { s: 'hurt' }), mk('camera_shake', { s: 0.4 }), mk('push', { o: 'other', v: [0, 7, 0] }), mk('say', { t: 'Mine!', s: 1.5 })]))
  g.add('Island', { terrain: { style: 'island', size: 190, height: 17, seed: 6, shore: 0.5, snow: 60 } })
  g.add('Sea', { scale: [1200, 1, 1200], water: { height: 0.35, length: 16 } })
  g.add('Rules', {}, [0, 0, 0], 'Rules')
  g.add('Zino', { ...orange, ground: 0.2 }, [0, 0, 26])
  g.add('Pip', { shape: 'bot', mat: { color: '#2f7bff' }, rot: [0, 200, 0], ground: 0 }, [-4, 0, 19], 'Guide')
  g.add('Trees', { scatter: { kind: 'trees', count: 75, radius: 55, seed: 5, minHeight: 2.6, clear: 10 } })
  g.add('Palms', { scatter: { kind: 'palms', count: 60, radius: 85, seed: 5, minHeight: 0.9 } })
  g.add('Rocks', { scatter: { kind: 'rocks', count: 70, radius: 85, seed: 3, slope: 0.7 } })
  g.add('Bushes', { scatter: { kind: 'bushes', count: 60, radius: 60, seed: 8, minHeight: 2 } })
  g.add('Flowers', { scatter: { kind: 'flowers', count: 260, radius: 50, seed: 3, minHeight: 2.2 } })
  let n = 0
  const drop = (x: number, z: number, up = 1) => g.add(n++ ? `Coin ${n}` : 'Coin', { ...coin, ground: up }, [x, 0, z], 'Coin')
  ring(8, 24, (x, z) => drop(x, z))
  ring(4, 46, (x, z) => drop(+(x * 0.8 + z * 0.35).toFixed(1), +(z * 0.8 - x * 0.35).toFixed(1)))
  // two floating rocks and a cloud platform, reached with jump pads
  const rocks: [number, number, number, number][] = [[9, 6, 6, 4], [15, 9.5, -2, 3.4], [7, 13, -9, 4.4]]
  rocks.forEach(([x, up, z, s], i) => {
    g.add(`Floating rock ${i + 1}`, { shape: 'rock' + (i % 3 + 1), scale: [s * 1.5, s * 0.8, s * 1.5], mat: { pattern: 'rock', scale: 0.3 }, body: { type: 'static' }, ground: up }, [x, 0, z])
    g.add(`Moss ${i + 1}`, { shape: 'cylinder', scale: [s * 1.1, 0.3, s * 1.1], mat: { pattern: 'grass', scale: 0.4 }, body: { type: 'static' }, ground: up + s * 0.4 }, [x, 0, z])
    drop(x, z, up + s * 0.4 + 1.1)
  })
  const pad = (name: string, x: number, z: number, up: number) => g.add(name, { shape: 'cylinder', scale: [1.8, 0.3, 1.8], mat: { color: '#21c7a8', glow: 2, emissive: '#21c7a8' }, body: { type: 'static' }, ground: up }, [x, 0, z], 'Jump pad')
  pad('Jump pad', 6, 11, 0.15)
  pad('Jump pad 2', 10.2, 5, 7.9)
  pad('Jump pad 3', 14.2, -3, 11.2)
  g.add('Camp fire', { particles: { preset: 'fire' }, light: { color: '#ff8a30', intensity: 30, range: 12 }, sound: { name: 'fire', volume: 0.6, range: 14 }, ground: 0.1 }, [-7, 0, 18])
  g.add('Crab', { shape: 'rounded', scale: [0.9, 0.55, 0.7], tag: 'enemy', mat: { color: '#e23b2e', shading: 'clearcoat' }, body: { type: 'kinematic' }, ground: 0.35 }, [24, 0, 0], 'Crab')
  g.add('Crab 2', { shape: 'rounded', scale: [0.9, 0.55, 0.7], tag: 'enemy', mat: { color: '#e23b2e', shading: 'clearcoat' }, body: { type: 'kinematic' }, ground: 0.35 }, [-24, 0, 0], 'Crab')
  g.add('Waves', { sound: { name: 'ocean', volume: 0.5, range: 200 } }, [0, 2, 0])
  g.add('Birds', { sound: { name: 'birds', volume: 0.4, range: 80 }, ground: 8 }, [0, 0, 0])
  g.write('island')
}

// ------------------------------------------------------------------ Dune Racer: C++
{
  const g = new Game('Dune Racer', { time: 17.2, clouds: 0.3, haze: 2, fog: 0.0035, fogColor: '#ffd9b0', azimuth: 60, warmth: 0.12, wind: 0.8 }, { music: 'action', musicVolume: 0.3 })
  const N = 12, RX = 88, RZ = 58
  g.cpp('Race', `
const int GATES = ${N};
const int LAPS = 2;

int gate = 0;
int lap = 1;
bool racing = false;
float began = 0;

// The gate to drive through next glows
void light() {
  for (int i = 0; i < GATES; i++) {
    for (string side : {"L", "R", "B"}) {
      Object post = find("Gate " + str(i + 1) + side);
      post.setColor(i == gate ? "#ffd23c" : "#8a7f76");
      post.setGlow(i == gate ? 3 : 0);
    }
  }
}

void start() {
  light();
  setLabel("Lap", "1 / " + str(LAPS));
  if (load("best race") > 0) setLabel("Best", str(load("best race")) + " s");
  wait(1);
  for (int n = 3; n > 0; n--) {
    showMessage(n, 0.8);
    playNote(60, 0.2, "chip");
    wait(0.8);
  }
  showMessage("Go!", 1);
  playNote(72, 0.6, "chip");
  broadcast("go");
  racing = true;
  began = time();
}

void update(float dt) {
  if (began == 0) player().setVelocity(vec3(0, player().velocity().y, 0));  // no early starts
  if (!racing) return;
  float t = round((time() - began) * 10) / 10;
  setLabel("Time", str(t) + " s");
  setLabel("Speed", str(int(player().speed() * 3.6)) + " km/h");

  vec3 middle = find("Gate " + str(gate + 1)).position();
  if (distance(player().position(), middle) > 8) return;
  playSound("powerup", 0.6);
  burst("sparkle", middle, 2);
  gate++;
  if (gate == GATES) {
    gate = 0;
    lap++;
    if (lap > LAPS) {
      racing = false;
      if (load("best race") == 0 || t < load("best race")) save("best race", t);
      int place = int(shared("finished")) + 1;
      win(place == 1 ? "You win! " + str(t) + " s" : "Place " + str(place) + " in " + str(t) + " s");
      return;
    }
    setLabel("Lap", str(lap) + " / " + str(LAPS));
    showMessage(lap == LAPS ? "Last lap!" : "Lap " + str(lap));
  }
  light();
}
`)
  g.cpp('Rival', `
// Steers toward one gate after another
const int GATES = ${N};
int gate = 0;
int laps = 0;
bool go = false;
float stuck = 0;
float skill = 0;

void start() { skill = random(0.72, 0.9); }

void onMessage(string message) {
  if (message == "go") go = true;
}

void update(float dt) {
  if (!go) return;
  vec3 target = find("Gate " + str(gate + 1)).position();
  vec3 way = target - position();
  way.y = 0;
  if (length(way) < 12) {
    gate++;
    if (gate == GATES) {
      gate = 0;
      laps++;
      if (laps == 2) { changeShared("finished"); go = false; drive(0, 0); say("Done!"); return; }
    }
    return;
  }
  way = normalize(way);
  float side = dot(way, right());
  float ahead = dot(way, forward());
  float steer = ahead < 0 ? (side > 0 ? 1.0 : -1.0) : clamp(side * 1.3, -1.0, 1.0);
  drive(skill * (1 - abs(steer) * 0.6), steer);

  // Turned over or wedged against something: start again at the gate
  stuck = speed() < 1.5 ? stuck + dt : 0;
  if (stuck > 3) {
    stuck = 0;
    setPosition(find("Gate " + str((gate + GATES - 1) % GATES + 1)).position());
    setVelocity(vec3(0, 0, 0));
    lookAt(target);
  }
}
`)
  g.add('Desert', { terrain: { style: 'dunes', size: 420, height: 4.5, seed: 4, low: 'sand', path: 'sand', slope: 'sand', grass: false, scale: 0.12 }, mat: { bump: 0.55 } })
  g.add('Race', {}, [0, 0, 0], 'Race')
  const car = (color: string, more = {}) => ({ shape: 'car', mat: { color, shading: 'clearcoat', metallic: 0.3, roughness: 0.3 }, car: { power: 720, ...more }, ground: 1 })
  g.add('Your car', { ...car('#ff5a1f'), rot: [0, -90, 0] }, [-12, 0, -RZ + 3])
  g.add('Rival 1', { ...car('#2f7bff', { drivable: false }), rot: [0, -90, 0] }, [-12, 0, -RZ - 3], 'Rival')
  g.add('Rival 2', { ...car('#1fae6a', { drivable: false }), rot: [0, -90, 0] }, [-19, 0, -RZ - 3], 'Rival')
  g.add('Rival 3', { ...car('#f2f2f2', { drivable: false }), rot: [0, -90, 0] }, [-19, 0, -RZ + 3], 'Rival')
  ring(N, RX, (x, z, i, a) => {
    const k = Math.atan2(RZ * Math.sin((-a * Math.PI) / 180), RX * Math.cos((-a * Math.PI) / 180)), ax = -Math.sin(k), az = Math.cos(k), n = i + 1
    g.add(`Gate ${n}`, { ground: 2 }, [x, 0, z])
    ;[['L', -7], ['R', 7]].forEach(([s, d]) => g.add(`Gate ${n}${s}`, { shape: 'cylinder', scale: [0.4, 10, 0.4], mat: { color: '#8a7f76' }, body: { type: 'static' }, ground: 3.2 }, [+(x + ax * (d as number)).toFixed(2), 0, +(z + az * (d as number)).toFixed(2)]))
    g.add(`Gate ${n}B`, { shape: 'rounded', scale: [0.5, 0.9, 15.4], rot: [0, +((Math.atan2(ax, az) * 180) / Math.PI).toFixed(1), 0], mat: { color: '#8a7f76' }, body: { type: 'none' }, ground: 8 }, [x, 0, z])
  }, RZ)
  g.add('Rocks', { scatter: { kind: 'rocks', count: 90, radius: 48, seed: 7, slope: 0.8, size: 1.8, color: '#e0a070' } })
  g.add('Far rocks', { scatter: { kind: 'rocks', count: 160, radius: 200, seed: 9, slope: 0.9, size: 4, clear: 115, color: '#e0a070' } })
  g.add('Oasis palms', { scatter: { kind: 'palms', count: 26, radius: 24, seed: 2 } })
  g.write('racer')
}

// ------------------------------------------------------------------ Playground: physics in first person, C++
{
  const g = new Game('Crash Lab', { time: 17.6, clouds: 0.35, azimuth: 215, haze: 1.6 }, {})
  g.cpp('Thrower', `
// Click, press F or tap Throw to launch a ball
vector<string> colors = {"#ff6a2b", "#2f7bff", "#ffc21a", "#21c7a8", "#ff5fa2"};
int thrown = 0;

void launch() {
  Object ball = create("sphere", cameraPosition() + cameraForward() * 1.3, colors[thrown % colors.size()]);
  thrown++;
  ball.setSize(0.5);
  ball.setPhysics("dynamic");
  ball.setBounce(0.5);
  ball.setMetal(0.2, 0.15);
  ball.setVelocity(cameraForward() * 30 + vec3(0, 2, 0));
  playSound("pop", 0.7, random(0.8, 1.2));
  wait(12);
  ball.destroy();
}

void start() {
  addButton("Throw", "f");
  showMessage("Knock everything down!", 3);
}
void onKey(string key) {
  if (key == "f" || key == "mouse") launch();
  if (key == "r") restart();
}
`)
  g.cpp('Topples', `
// Scores once when it has been knocked away from where it stood
vec3 home;
bool counted = false;

void start() {
  wait(1);
  home = position();
}
void update(float dt) {
  if (counted || time() < 1.5) return;
  if (distance(position(), home) > 1.2) {
    counted = true;
    addScore(1);
  }
}
`)
  g.cpp('Barrel', `
// Blows up when something hits it hard
bool gone = false;

void onCollision(Object other) {
  if (gone || time() < 1) return;
  if (other.speed() < 7 && speed() < 7) return;
  gone = true;
  wait(0.05);
  explode(position(), 7, 15);
  playSoundHere("explosion", 1.5);
  cameraShake(0.5, 0.5);
  addScore(3);
  destroy();
}
`)
  const box = (name: string, pos: V3, scale: V3, mat: object, more = {}) => g.add(name, { shape: 'cube', scale, mat, body: { type: 'static' }, ...more }, pos)
  box('Floor', [0, -0.5, 0], [44, 1, 44], { pattern: 'tiles', scale: 0.35, color: '#efe9e0', roughness: 0.2 })
  box('Wall back', [0, 2.5, -22], [44, 5, 0.6], { pattern: 'concrete' })
  box('Wall left', [-22, 2.5, 0], [0.6, 5, 44], { pattern: 'bricks' })
  box('Wall right', [22, 2.5, 0], [0.6, 5, 44], { pattern: 'bricks' })
  box('Rail', [0, 0.6, 22], [44, 1.2, 0.4], { pattern: 'metal' })
  g.add('You', { shape: 'bot', mat: { color: '#ff6a2b' }, player: { view: 'first' } }, [0, 0.1, 16], 'Thrower')
  for (let y = 0, n = 0; y < 5; y++) for (let x = 0; x < 5 - y; x++) g.add(`Crate ${++n}`, { shape: 'cube', scale: [1.2, 1.2, 1.2], mat: { pattern: 'planks', scale: 0.8 }, body: { type: 'dynamic' } }, [+(-9 + x * 1.25 + y * 0.625).toFixed(3), 0.6 + y * 1.2, -8], 'Topples')
  for (let y = 0, n = 0; y < 7; y++) for (let i = 0; i < 6; i++) { const a = ((i + (y % 2) / 2) / 6) * Math.PI * 2; g.add(`Brick ${++n}`, { shape: 'cube', scale: [1.5, 0.55, 0.6], rot: [0, +((-a * 180) / Math.PI).toFixed(1), 0], mat: { color: y % 2 ? '#f4efe6' : '#e2543a', roughness: 0.6 }, body: { type: 'dynamic' } }, [+(8 + Math.sin(a) * 1.75).toFixed(3), 0.275 + y * 0.55, +(-10 - Math.cos(a) * 1.75).toFixed(3)], 'Topples') }
  for (let i = 0; i < 26; i++) { const a = -0.9 + i * 0.072; g.add(`Domino ${i + 1}`, { shape: 'rounded', scale: [0.9, 1.6, 0.22], rot: [0, +((-a * 180) / Math.PI + 90).toFixed(1), 0], mat: { color: ['#ff6a2b', '#ffc21a', '#21c7a8', '#2f7bff', '#ff5fa2'][i % 5] }, body: { type: 'dynamic', friction: 0.4 } }, [+(Math.sin(a) * 12).toFixed(3), 0.8, +(9 - Math.cos(a) * 12).toFixed(3)], 'Topples') }
  ;([[-3, -13], [2.5, -15], [13.5, -5], [-14, -13], [-14.8, -5]] as [number, number][]).forEach(([x, z], i) => g.add(`Barrel ${i + 1}`, { shape: 'cylinder', scale: [0.9, 1.3, 0.9], mat: { color: '#d8311f', pattern: 'rust', scale: 0.6 }, body: { type: 'dynamic', mass: 60 } }, [x, 0.65, z], 'Barrel'))
  for (let i = 0; i < 10; i++) { const row = Math.floor((Math.sqrt(8 * i + 1) - 1) / 2), k = i - (row * (row + 1)) / 2; g.add(`Pin ${i + 1}`, { shape: 'capsule', scale: [0.42, 0.75, 0.42], mat: { color: '#ffffff', roughness: 0.15, shading: 'clearcoat' }, body: { type: 'dynamic', mass: 4 } }, [+(15 + (k - row / 2) * 1).toFixed(2), 0.75, +(-12 - row * 0.9).toFixed(2)], 'Topples') }
  g.add('Glass', { shape: 'cube', scale: [7, 3, 0.15], mat: { color: '#cfefff', glass: true, roughness: 0.02, opacity: 0.18 }, body: { type: 'dynamic', mass: 80 } }, [0, 1.5, -18.5], 'Topples')
  g.add('Chrome ball', { shape: 'sphere', scale: [2.4, 2.4, 2.4], mat: { color: '#ffffff', metallic: 1, roughness: 0.05 }, body: { type: 'dynamic', mass: 400 } }, [-16, 1.2, 4])
  g.add('Gold ball', { shape: 'sphere', scale: [1.8, 1.8, 1.8], mat: { color: '#ffc861', metallic: 1, roughness: 0.18 }, body: { type: 'dynamic', mass: 300 } }, [16, 0.9, 5])
  ;[[-21, '#ff3d8b'], [21, '#37b6ff']].forEach(([x, c], i) => { for (const z of [-14, 0, 14]) g.add(`Neon ${i * 3 + (z + 14) / 14 + 1}`, { shape: 'capsule', scale: [0.16, 1.8, 0.16], mat: { color: c, emissive: c, glow: 9 }, light: { color: c as string, intensity: 22, range: 11, shadow: false } }, [x as number, 2.6, z]) })
  g.write('playground')
}

// ------------------------------------------------------------------ Neon Climb: night obstacle course, blocks and a custom shader
{
  const g = new Game('Neon Climb', { time: 23.4, clouds: 0.12, exposure: 1.1, ambient: 2.2, sun: 2, bloom: 0.1, fog: 0.012, fogColor: '#7a5cff', fogBase: -14, fogFalloff: 0.09, saturation: 1.15, vignette: 0.45 }, { music: 'space', musicVolume: 0.4 })
  g.blocks('Climber', () => program(
    [mk('on_start'), mk('message', { t: 'Reach the portal!', s: 3 }), mk('var_set_num', { v: 'falls', x: 0 }), mk('set_game', { n: 'falls', v: 0 })],
    [mk('on_touch', { who: 'tag', tag: 'checkpoint' }), mk('if', { c: mk('not', { a: mk('compare', { a: mk('value_of', { n: 'used', o: 'other' }), op: '=', b: 1 }) }), body: [mk('set_value', { n: 'used', o: 'other', v: 1 }), mk('var_set_obj', { v: 'checkpoint', x: mk('object', { v: 'other' }) }), mk('set_color', { o: 'other', c: '#37ff9c' }), mk('set_glow', { o: 'other', g: 5 }), mk('play_sound', { s: 'powerup' })] })],
    [mk('on_update'), mk('if', { c: mk('compare', { a: mk('coord', { a: 'y', v: mk('position') }), op: '<', b: mk('arith', { a: mk('coord', { a: 'y', v: mk('position', { o: mk('var_obj', { v: 'checkpoint' }) }) }), op: '-', b: 9 }) }), body: [mk('var_change', { v: 'falls', x: 1 }), mk('set_game', { n: 'falls', v: mk('var_num', { v: 'falls' }) }), mk('play_sound', { s: 'whoosh' }), mk('set_velocity', { v: [0, 0, 0] }), mk('go_to', { p: mk('vec_add', { a: mk('position', { o: mk('var_obj', { v: 'checkpoint' }) }), b: [0, 1, 0] }) })] })]))
  g.blocks('Slider', () => program([mk('on_start'), mk('forever', { body: [mk('glide_by', { p: [5, 0, 0], t: 2.2 }), mk('glide_by', { p: [-5, 0, 0], t: 2.2 })] })]))
  g.blocks('Lift', () => program([mk('on_start'), mk('forever', { body: [mk('glide_by', { p: [0, 5, 0], t: 2.5 }), mk('wait', { t: 1 }), mk('glide_by', { p: [0, -5, 0], t: 2.5 }), mk('wait', { t: 1 })] })]))
  g.blocks('Spinner', () => program([mk('on_update'), mk('turn', { a: mk('arith', { a: 70, op: '×', b: mk('dt') }) })]))
  g.blocks('Blinker', () => program([mk('on_start'), mk('forever', { body: [mk('show'), mk('wait', { t: 2.2 }), mk('repeat', { n: 3, body: [mk('set_opacity', { v: 0.35 }), mk('wait', { t: 0.12 }), mk('set_opacity', { v: 1 }), mk('wait', { t: 0.12 })] }), mk('hide'), mk('wait', { t: 1.3 })] })]))
  g.blocks('Jump pad', () => program([mk('on_touch', { who: 'anything' }), mk('jump', { o: 'other', h: 6 }), mk('play_sound', { s: 'jump' }), mk('burst', { p: 'sparkle', v: mk('position') })]))
  g.blocks('Portal', () => program([mk('on_update'), mk('turn', { a: mk('arith', { a: 30, op: '×', b: mk('dt') }) })], [mk('on_touch'), mk('burst', { p: 'fireworks', v: mk('position') }), mk('play_sound', { s: 'win' }), mk('win', { t: 'You reached the top!' })]))
  const pal = ['#ff3d8b', '#37b6ff', '#ffb52e', '#37ff9c', '#a56bff']
  let k = 0
  const slab = (name: string, pos: V3, size: V3, script?: string, more = {}) => {
    const c = pal[k++ % pal.length]
    const id = g.add(name, { shape: 'rounded', scale: size, mat: { color: '#b9b0ee', pattern: 'scifi', metallic: 0.2, roughness: 0.4 }, body: { type: script && script !== 'Blinker' ? 'kinematic' : 'static' }, ...more }, pos, ...(script ? [script] : []))
    // a glowing rim under each platform
    g.add(name + ' rim', { parent: id, shape: 'rounded', scale: [1.05, 0.35, 1.05], shadow: false, mat: { color: c, emissive: c, glow: 5 } }, [0, -0.28, 0])
    return id
  }
  const check = (n: number, pos: V3) => g.add(`Checkpoint ${n}`, { shape: 'cylinder', tag: 'checkpoint', scale: [1.7, 0.1, 1.7], mat: { color: '#6b6780', emissive: '#37ff9c', glow: 0.3 }, body: { type: 'static', sensor: true }, light: { color: '#37ff9c', intensity: 10, range: 6, shadow: false } }, pos)
  g.add('Zino', { ...orange, player: { view: 'third', jump: 1.9, jumps: 2 } }, [0, 0.5, 0], 'Climber')
  slab('Start', [0, 0, 0], [7, 0.7, 7]); check(1, [0, 0.38, 0])
  slab('Step 1', [0, 0.6, -6.5], [3, 0.6, 3]); slab('Step 2', [2.5, 1.6, -10.5], [2.6, 0.6, 2.6]); slab('Step 3', [-1, 2.6, -14.5], [2.6, 0.6, 2.6])
  slab('Slider 1', [-3, 3.2, -19], [3, 0.6, 3], 'Slider'); slab('Slider 2', [2, 3.8, -24], [3, 0.6, 3], 'Slider')
  slab('Rest', [0, 4.4, -30], [6, 0.7, 6]); check(2, [0, 4.8, -30])
  slab('Blink 1', [5.5, 5, -32], [2.6, 0.5, 2.6], 'Blinker'); slab('Blink 2', [9.8, 5.6, -33], [2.6, 0.5, 2.6], 'Blinker'); slab('Blink 3', [14, 6.2, -32], [2.6, 0.5, 2.6], 'Blinker')
  slab('Lift', [18.5, 6.4, -32], [3.4, 0.5, 3.4], 'Lift')
  slab('Ledge', [18.5, 11.6, -26.5], [5, 0.7, 5]); check(3, [18.5, 12, -26.5])
  slab('Spinning bridge', [18.5, 12.2, -17.5], [2.2, 0.5, 11], 'Spinner')
  slab('Island', [18.5, 12.8, -8.5], [4.5, 0.7, 4.5]); check(4, [19.6, 13.2, -7.4])
  g.add('Jump pad', { shape: 'cylinder', scale: [1.6, 0.3, 1.6], mat: { color: '#21c7a8', glow: 4, emissive: '#21c7a8' }, body: { type: 'static' } }, [17.4, 13.3, -9.6], 'Jump pad')
  slab('High road', [12, 18, -9.5], [5, 0.6, 3]); slab('High road 2', [6, 18.8, -8], [3, 0.6, 3]); slab('Slider 3', [-1.5, 19.4, -8], [3, 0.6, 3], 'Slider')
  slab('Summit', [-7, 20, -8], [8, 0.8, 8])
  g.add('Portal', { shape: 'torus', scale: [3.6, 3.6, 3.6], rot: [90, 0, 0], mat: { shader: 'portal' }, body: { type: 'static', sensor: true, shape: 'box' }, light: { color: '#ff6a2b', intensity: 60, range: 16 } }, [-8, 22.4, -8], 'Portal')
  g.add('Portal sparks', { particles: { preset: 'magic', rate: 2 } }, [-8, 21, -8])
  // towers in the mist
  let r = 7
  const rnd = () => ((r = (r * 16807) % 2147483647) / 2147483647)
  for (let i = 0; i < 46; i++) { const a = rnd() * 6.283, d = 48 + rnd() * 90, h = 20 + rnd() * 55, c = pal[i % 5], id = g.add(`Tower ${i + 1}`, { shape: 'cube', scale: [5 + rnd() * 7, h, 5 + rnd() * 7], rot: [0, Math.round(rnd() * 90), 0], mat: { color: '#1b1730', roughness: 0.4, metallic: 0.3 } }, [+(Math.sin(a) * d + 6).toFixed(1), +(h / 2 - 45 + rnd() * 12).toFixed(1), +(Math.cos(a) * d - 15).toFixed(1)]); g.add(`Tower light ${i + 1}`, { parent: id, shape: 'cube', shadow: false, scale: [1.02, 0.006, 1.02], mat: { color: c, emissive: c, glow: 7 } }, [0, +(0.2 + rnd() * 0.28).toFixed(2), 0]) }
  // its menus come from the UI tab
  g.settings = { ...g.settings, uiStyle: 'neon' }
  g.screens = withScreens({ name: g.name, startScene: 'main', scenes: [], scripts: [], assets: [], shaders: [], settings: g.settings }, ['menu', 'display', 'pause', 'settings', 'win'])[0].screens!
  for (const s of g.screens) {
    s.items = s.items.filter((i) => i.name !== 'Best')
    for (const i of s.items) if (i.name === 'Score') Object.assign(i, { name: 'Falls', text: 'Falls: {falls}', icon: 'down', w: 300 }); else if (i.name === 'Points') Object.assign(i, { name: 'Your time', text: '{time:time}   {falls} falls', icon: 'clock', w: 700 })
  }
  g.write('obby', [{ id: 'portal', name: 'Portal', code: `// A ring of moving light
void surface(SurfaceIn i, inout Surface s) {
  float a = atan(i.localPos.z, i.localPos.x);
  float wave = sin(a * 6.0 - i.time * 4.0) * 0.5 + 0.5;
  float rim = pow(1.0 - max(dot(i.normal, i.viewDir), 0.0), 2.0);
  s.color = mix(vec3(0.10, 0.02, 0.20), vec3(1.0, 0.35, 0.10), wave);
  s.emissive = mix(vec3(0.5, 0.1, 1.6), vec3(3.2, 1.0, 0.2), wave) * (0.6 + rim * 2.0);
  s.roughness = 0.25;
}
` }])
}

// ------------------------------------------------------------------ 800 Rush: a big one, with its own folder
{
  const p = rush()
  writeFileSync(join(root, 'games/rush.zino'), JSON.stringify(p))
  console.log('rush', p.scenes.reduce((n, s) => n + s.objects.length, 0), 'objects')
}
