/**
 * The block language. Every block is one line: how it reads, what fits in it, and the C++ it writes.
 *
 *   {name:kind=default}   a slot. Kinds: num text any bool obj vec color key sound song shape effect puff anim pattern tag instrument (values)
 *                         and  menu:a|b|c  var:type  (fixed choices). `body` holds other blocks.
 *   $name in the code     the slot's C++.   ${name} an indented body.   $o. a call on an object ("self" needs no prefix)
 */
export type Out = 'num' | 'text' | 'bool' | 'obj' | 'vec' | 'list'
export interface Slot { name: string; kind: string; def: string; label?: string }
export interface Def {
  type: string
  cat: string
  form: 'hat' | 'do' | 'end' | Out
  text: string
  code: string
  tip: string
  slots: Slot[]
  prec: number
}
export const CATEGORIES: [string, string][] = [
  ['Events', '#d99000'], ['Motion', '#3f7fe0'], ['Physics', '#0f97a8'], ['Looks', '#a058d6'], ['Sound', '#c94f9b'], ['Control', '#d9701f'],
  ['Sensing', '#2a93c9'], ['Objects', '#c2453e'], ['Game', '#c28a12'], ['Screens', '#0e8f8f'], ['Camera', '#5f6ad1'], ['World', '#2f9d6a'], ['Math', '#3f9a3f'], ['Text', '#4b8f7a'], ['Variables', '#e0622a'], ['Functions', '#b5446e'],
]
export const CHOICES: Record<string, string[]> = {
  key: ['space', 'left', 'right', 'up', 'down', 'enter', 'shift', 'mouse', ...'abcdefghijklmnopqrstuvwxyz0123456789'],
  shape: ['cube', 'rounded', 'sphere', 'cylinder', 'capsule', 'cone', 'torus', 'ring', 'plane', 'wedge', 'pyramid', 'gem', 'star', 'heart', 'arch', 'stairs', 'rock1', 'rock2', 'rock3', 'crystal', 'mushroom', 'flower1'],
  effect: ['fire', 'smoke', 'sparks', 'magic', 'steam', 'snow', 'rain', 'leaves', 'fireflies', 'bubbles', 'hearts', 'none'],
  puff: ['explosion', 'confetti', 'sparkle', 'splash', 'puff', 'dust', 'hit', 'fireworks', 'hearts'],
  anim: ['wave', 'dance', 'cheer', 'sit', 'none'],
  song: ['adventure', 'happy', 'calm', 'action', 'spooky', 'space'],
  // filled again from the engine at start, so new ones show up by themselves
  sound: ['coin', 'jump', 'laser', 'explosion', 'hit', 'thud', 'step', 'powerup', 'win', 'lose', 'click', 'pop', 'whoosh', 'splash', 'door', 'magic', 'hurt', 'bell', 'skid', 'alarm', 'engine', 'hum', 'wind', 'rain', 'ocean', 'fire', 'birds', 'crickets'],
  pattern: ['none', 'grid', 'bricks', 'planks', 'wood', 'marble', 'cobblestone', 'rock', 'grass', 'dirt', 'sand', 'snow', 'concrete', 'metal', 'rust', 'tiles', 'fabric', 'scifi', 'leather', 'ice', 'bark', 'roof'],
  instrument: ['piano', 'bell', 'bass', 'pluck', 'strings', 'flute', 'drum', 'chip'],
}
/** The list blocks in the toolbox show; the engine fills in the real names at start. */
export function setChoices(n: Record<string, string[]>) { Object.assign(CHOICES, n) }

const defs: Def[] = []
function b(type: string, cat: string, form: Def['form'], text: string, code: string, tip: string, prec = 20) {
  const slots: Slot[] = []
  for (const m of text.matchAll(/\{(\w+)(?::(menu:[^}]+|[^}=]+))?(?:=([^}]*))?\}/g)) slots.push({ name: m[1], kind: m[2] ?? 'body', def: m[3] ?? '' })
  defs.push({ type, cat, form, text, code, tip, slots, prec })
}

// ---- events. `code` is only the header; blocks below become the body.
b('on_start', 'Events', 'hat', 'when the game starts', 'void start()', 'Runs once when you press Play')
b('on_update', 'Events', 'hat', 'every frame', 'void update(float dt)', 'Runs about 60 times a second')
b('on_every', 'Events', 'hat', 'every {t:num=1} seconds', 'every $t', 'Runs again and again with a pause in between')
b('on_key', 'Events', 'hat', 'when {key:key=space} is pressed', 'key $key', 'Runs when a key or touch button is pressed')
b('on_touch', 'Events', 'hat', 'when {who:menu:the player|anything|tag|name} {tag:menu_text=enemy} touches this', 'touch $who $tag', 'Runs when something bumps into or enters this object. The word is used for tag and name')
b('on_leave', 'Events', 'hat', 'when {who:menu:the player|anything|tag|name} {tag:menu_text=enemy} stops touching this', 'leave $who $tag', 'Runs when something moves away again')
b('on_click', 'Events', 'hat', 'when this is clicked or tapped', 'void onClick()', 'Runs when the player taps this object')
b('on_message', 'Events', 'hat', 'when I get the message {m:menu_text=go}', 'message $m', 'Runs when another script sends this message')
b('on_destroy', 'Events', 'hat', 'when this is destroyed', 'void onDestroy()', 'Runs just before this object is removed')
b('broadcast', 'Events', 'do', 'tell everyone {m:text=go}', 'broadcast($m);', 'Sends a message to every object')
b('send', 'Events', 'do', 'tell {o:obj=player} the message {m:text=go}', '$o.send($m);', 'Sends a message to one object')

// ---- motion
b('move_by', 'Motion', 'do', 'move {o:obj=self} by x {x:num=0} y {y:num=1} z {z:num=0}', '$o.move($x, $y, $z);', 'Moves by an amount in metres. y is up')
b('go_to', 'Motion', 'do', 'put {o:obj=self} at {p:vec=0,1,0}', '$o.setPosition($p);', 'Jumps straight to a place')
b('glide_to', 'Motion', 'do', 'glide {o:obj=self} to {p:vec=0,3,0} in {t:num=1} seconds', '$o.glideTo($p, $t);', 'Slides smoothly and waits until it arrives')
b('glide_by', 'Motion', 'do', 'glide {o:obj=self} by {p:vec=0,3,0} in {t:num=1} seconds', '$o.glideTo($o.position() + $p, $t);', 'Slides by an amount and waits until it arrives')
b('move_forward', 'Motion', 'do', 'move {o:obj=self} forward {d:num=1}', '$o.moveForward($d);', 'Moves the way it faces')
b('move_toward', 'Motion', 'do', 'move {o:obj=self} toward {t:obj=player} by {d:num=0.05}', '$o.moveToward($t.position(), $d);', 'One small step toward another object. Use it every frame')
b('turn', 'Motion', 'do', 'turn {o:obj=self} by {a:num=15} degrees', '$o.turn($a);', 'Turns left, or right with a negative number')
b('rotate', 'Motion', 'do', 'rotate {o:obj=self} by {r:vec=0,90,0}', '$o.rotate($r);', 'Turns around the x, y and z axes, in degrees')
b('set_rotation', 'Motion', 'do', 'set rotation of {o:obj=self} to {r:vec=0,0,0}', '$o.setRotation($r);', 'In degrees')
b('look_at', 'Motion', 'do', 'turn {o:obj=self} to face {t:obj=player}', '$o.lookAt($t.position());', 'Stays upright')
b('set_size', 'Motion', 'do', 'set size of {o:obj=self} to {s:num=2}', '$o.setSize($s);', '1 is the normal size')
b('position', 'Motion', 'vec', 'position of {o:obj=self}', '$o.position()', 'Where an object is')
b('forward', 'Motion', 'vec', 'direction {o:obj=self} faces', '$o.forward()', 'A direction with length 1')
b('coord', 'Motion', 'num', '{a:menu:x|y|z} of {v:vec=0,0,0}', '$v.$a', 'One part of a position')

// ---- physics
b('push', 'Physics', 'do', 'push {o:obj=self} by {v:vec=0,6,0}', '$o.push($v);', 'One quick kick')
b('set_velocity', 'Physics', 'do', 'set speed of {o:obj=self} to {v:vec=0,0,-5}', '$o.setVelocity($v);', 'Metres per second in x, y and z')
b('jump', 'Physics', 'do', 'make {o:obj=self} jump {h:num=2} high', '$o.jump($h);', 'Height in metres')
b('spin', 'Physics', 'do', 'spin {o:obj=self} by {v:vec=0,180,0}', '$o.spin($v);', 'Degrees per second. For objects with physics')
b('explode', 'Physics', 'do', 'explode at {p:vec=0,1,0} size {r:num=6} power {f:num=12}', 'explode($p, $r, $f);', 'Throws things around')
b('set_physics', 'Physics', 'do', 'set physics of {o:obj=self} to {t:menu:dynamic|static|kinematic|trigger|none}', '$o.setPhysics("$t");', 'dynamic falls and rolls, static stays put, trigger can be walked through')
b('set_bounce', 'Physics', 'do', 'set bounce of {o:obj=self} to {v:num=0.8}', '$o.setBounce($v);', '0 to 1')
b('set_gravity_scale', 'Physics', 'do', 'set weight of {o:obj=self} to {v:num=0.2}', '$o.setGravityScale($v);', '1 is normal, 0 floats, negative falls up')
b('velocity', 'Physics', 'vec', 'velocity of {o:obj=self}', '$o.velocity()', 'Speed in x, y and z')
b('speed', 'Physics', 'num', 'speed of {o:obj=self}', '$o.speed()', 'Metres per second')
b('drive', 'Physics', 'do', 'drive {o:obj=self} gas {g:num=1} steer {s:num=0}', '$o.drive($g, $s);', 'For cars. Both go from -1 to 1. Use it every frame')

// ---- looks
b('say', 'Looks', 'do', '{o:obj=self} says {t:any=Hello!} for {s:num=3} seconds', '$o.say($t, $s);', 'Shows a speech bubble')
b('set_color', 'Looks', 'do', 'set colour of {o:obj=self} to {c:color=#ff6a2b}', '$o.setColor($c);', 'Paints an object')
b('set_glow', 'Looks', 'do', 'set glow of {o:obj=self} to {g:num=3}', '$o.setGlow($g);', '0 turns it off')
b('set_opacity', 'Looks', 'do', 'set opacity of {o:obj=self} to {v:num=0.5}', '$o.setOpacity($v);', '0 is invisible, 1 is solid')
b('set_pattern', 'Looks', 'do', 'cover {o:obj=self} with {p:pattern=bricks}', '$o.setPattern($p);', 'Surface material')
b('set_shape', 'Looks', 'do', 'change shape of {o:obj=self} to {p:shape=sphere}', '$o.setShape($p);', '')
b('show', 'Looks', 'do', 'show {o:obj=self}', '$o.show();', 'Makes it visible and solid')
b('hide', 'Looks', 'do', 'hide {o:obj=self}', '$o.hide();', 'Nothing can bump into it while hidden')
b('play_anim', 'Looks', 'do', 'animate {o:obj=self} with {a:anim=wave}', '$o.play($a);', 'Animations you made on the object, from a 3D model, or built into bots')
b('play_anim_wait', 'Looks', 'do', 'animate {o:obj=self} with {a:anim=wave} and wait', '$o.playAndWait($a);', 'Goes on when the animation has finished once')
b('anim_speed', 'Looks', 'do', 'set animation speed of {o:obj=self} to {v:num=2}', '$o.setAnimationSpeed($v);', '1 is normal, 2 is twice as fast, 0 stands still')
b('is_animating', 'Looks', 'bool', 'is {o:obj=self} playing {a:anim=wave}?', '$o.isPlaying($a)', 'For animations made in the timeline')
b('set_text', 'Looks', 'do', 'set words of {o:obj=self} to {t:any=Hi!}', '$o.setText($t);', 'For text objects')
b('burst', 'Looks', 'do', 'puff of {p:puff=confetti} at {v:vec=0,1,0}', 'burst($p, $v);', 'One burst of particles')
b('set_particles', 'Looks', 'do', 'set particles of {o:obj=self} to {p:effect=fire}', '$o.setParticles($p);', 'Keeps going until set to none')
b('set_light', 'Looks', 'do', 'set brightness of {o:obj=self} to {v:num=20}', '$o.setLight($v);', 'For lights')

// ---- sound
b('play_sound', 'Sound', 'do', 'play sound {s:sound=coin}', 'playSound($s);', 'Built-in effects and your own files')
b('play_sound_at', 'Sound', 'do', 'play sound {s:sound=pop} from {o:obj=self}', '$o.playSoundHere($s);', 'Quieter when far away')
b('play_note', 'Sound', 'do', 'play note {n:num=60} on {i:instrument=piano} for {t:num=0.4} seconds', 'playNote($n, $t, $i);', '60 is middle C')
b('play_music', 'Sound', 'do', 'play music {m:song=adventure}', 'playMusic($m);', '')
b('stop_music', 'Sound', 'do', 'stop the music', 'stopMusic();', '')

// ---- control
b('wait', 'Control', 'do', 'wait {t:num=1} seconds', 'wait($t);', 'Only this script waits. Everything else keeps going')
b('repeat', 'Control', 'do', 'repeat {n:num=10} times {body}', 'for (int $i = 0; $i < $n; $i++) {${body}}', '')
b('forever', 'Control', 'end', 'forever {body}', 'while (true) {${body}+nextFrame();+}', 'Runs once per frame')
b('if', 'Control', 'do', 'if {c:bool} then {body}', 'if ($c) {${body}}', '')
b('if_else', 'Control', 'do', 'if {c:bool} then {body} else {other}', 'if ($c) {${body}} else {${other}}', '')
b('while', 'Control', 'do', 'repeat while {c:bool} {body}', 'while ($c) {${body}+nextFrame();+}', 'Checks once per frame')
b('count', 'Control', 'do', 'count {v:var:num=i} from {a:num=1} to {z:num=10} {body}', 'for ($v = $a; $v <= $z; $v++) {${body}}', '')
b('wait_until', 'Control', 'do', 'wait until {c:bool}', 'while (!$c) nextFrame();', '')
b('stop', 'Control', 'end', 'stop this script', 'return;', 'Ends this stack of blocks')
b('cpp', 'Control', 'do', 'C++ {code:menu_text=print("hi");}', '$code', 'One line of real C++, for anything without a block')

// ---- sensing
b('key_down', 'Sensing', 'bool', 'is {k:key=space} held down?', 'keyDown($k)', '')
b('touching', 'Sensing', 'bool', 'is {a:obj=self} touching {o:obj=player}?', '$a.isTouching($o)', '')
b('distance', 'Sensing', 'num', 'distance from {a:obj=self} to {o:obj=player}', '$a.distanceTo($o)', 'In metres')
b('on_ground', 'Sensing', 'bool', 'is {o:obj=player} on the ground?', '$o.onGround()', '')
b('pointer', 'Sensing', 'vec', 'place under the finger or mouse', 'pointer()', '')
b('pointer_down', 'Sensing', 'bool', 'is the screen pressed?', 'pointerDown()', '')
b('axis', 'Sensing', 'num', 'joystick {a:menu:left/right|up/down}', 'axis $a', '-1 to 1, from keys or the touch joystick')
b('time', 'Sensing', 'num', 'seconds played', 'time()', '')
b('dt', 'Sensing', 'num', 'seconds since last frame', 'dt', 'Only inside "every frame"')

// ---- objects
b('object', 'Objects', 'obj', '{v:object=self}', 'object', 'Pick an object. "the other one" is what touched this object')
b('spawn', 'Objects', 'do', 'make a copy of {n:name=Coin} at {p:vec=0,3,0}', 'spawn($n, $p);', 'Copies an object of this scene')
b('spawned', 'Objects', 'obj', 'new copy of {n:name=Coin} at {p:vec=0,3,0}', 'spawn($n, $p)', 'Makes a copy and gives it to you')
b('create', 'Objects', 'obj', 'new {s:shape=sphere} at {p:vec=0,3,0} coloured {c:color=#ff6a2b}', 'create($s, $p, $c)', 'Makes a new object')
b('destroy', 'Objects', 'do', 'destroy {o:obj=self}', '$o.destroy();', 'Removes an object from the game')
b('attach', 'Objects', 'do', 'attach {o:obj=self} to {t:obj=player}', '$o.attachTo($t);', 'They move together from now on')
b('exists', 'Objects', 'bool', 'does {o:obj=player} exist?', '$o.exists()', '')
b('nearest', 'Objects', 'obj', 'nearest object with tag {t:text=enemy}', 'findTag($t)', '')
b('count_tag', 'Objects', 'num', 'how many with tag {t:text=enemy}', 'countTag($t)', '')
b('has_tag', 'Objects', 'bool', 'does {o:obj=other} have tag {t:text=enemy}?', '$o.hasTag($t)', '')
b('name_of', 'Objects', 'text', 'name of {o:obj=self}', '$o.name()', '')
b('set_value', 'Objects', 'do', 'set {n:menu_text=health} of {o:obj=self} to {v:num=3}', '$o.setValue("$n", $v);', 'Every object can carry its own numbers')
b('change_value', 'Objects', 'do', 'change {n:menu_text=health} of {o:obj=self} by {v:num=-1}', '$o.changeValue("$n", $v);', '')
b('value_of', 'Objects', 'num', '{n:menu_text=health} of {o:obj=self}', '$o.value("$n")', '')

// ---- game
b('add_score', 'Game', 'do', 'add {n:num=1} to the score', 'addScore($n);', '')
b('set_score', 'Game', 'do', 'set the score to {n:num=0}', 'setScore($n);', '')
b('score', 'Game', 'num', 'score', 'score()', '')
b('message', 'Game', 'do', 'show message {t:any=Go!} for {s:num=2} seconds', 'showMessage($t, $s);', 'Big text in the middle of the screen')
b('label', 'Game', 'do', 'show {n:menu_text=Lives} as {v:any=3}', 'setLabel("$n", $v);', 'A named value in the corner')
b('bar', 'Game', 'do', 'show bar {n:menu_text=Health} at {v:num=1} coloured {c:color=#37c871}', 'setBar("$n", $v, $c);', 'From 0 (empty) to 1 (full)')
b('add_button', 'Game', 'do', 'add touch button {l:menu_text=Fire} for key {k:key=f}', 'addButton("$l", $k);', 'So the game also works on a tablet')
b('win', 'Game', 'end', 'win with {t:text=You win!}', 'win($t);', '')
b('lose', 'Game', 'end', 'lose with {t:text=Game over}', 'lose($t);', '')
b('load_scene', 'Game', 'end', 'go to scene {s:scene=Main}', 'loadScene($s);', '')
b('restart', 'Game', 'end', 'restart this scene', 'restart();', '')
b('save', 'Game', 'do', 'remember {v:num=0} as {n:menu_text=best}', 'save("$n", $v);', 'Still there the next time the game is opened')
b('load', 'Game', 'num', 'remembered {n:menu_text=best}', 'load("$n")', '0 if there is none yet')

b('set_game', 'Game', 'do', 'set game value {n:menu_text=lives} to {v:num=3}', 'setShared("$n", $v);', 'A number that every script and every screen can see')
b('change_game', 'Game', 'do', 'change game value {n:menu_text=lives} by {v:num=-1}', 'changeShared("$n", $v);', 'Bars and texts on your screens follow by themselves')
b('game_value', 'Game', 'num', 'game value {n:menu_text=lives}', 'shared("$n")', 'Also what a slider or switch has set')

// ---- screens from the UI tab
b('on_button', 'Screens', 'hat', 'when button {n:uiitem} is clicked', 'button $n', 'Also runs while a menu makes the game wait')
b('on_change', 'Screens', 'hat', 'when {n:uiitem} is changed', 'change $n', 'Runs when the player moves a slider or flips a switch')
b('on_screen', 'Screens', 'hat', 'when screen {n:uiscreen} opens', 'screen $n', '')
b('show_screen', 'Screens', 'do', 'open screen {n:uiscreen}', 'showScreen($n);', '')
b('hide_screen', 'Screens', 'do', 'close screen {n:uiscreen}', 'hideScreen($n);', '')
b('hide_top', 'Screens', 'do', 'close the menu on top', 'hideScreen();', '')
b('screen_open', 'Screens', 'bool', 'is screen {n:uiscreen} open?', 'screenOpen($n)', '')
b('ui_text', 'Screens', 'do', 'set the words of {n:uiitem} to {t:any=Hello}', 'setUiText($n, $t);', '')
b('ui_set', 'Screens', 'do', 'set {n:uiitem} to {v:num=1}', 'setUiValue($n, $v);', 'Moves a bar, dial, slider or switch')
b('ui_value', 'Screens', 'num', 'value of {n:uiitem}', 'uiValue($n)', 'Switches are 0 or 1')
b('ui_show', 'Screens', 'do', 'show {n:uiitem}', 'showUi($n);', '')
b('ui_hide', 'Screens', 'do', 'hide {n:uiitem}', 'showUi($n, false);', '')
b('ui_on', 'Screens', 'do', 'let {n:uiitem} be used', 'enableUi($n);', '')
b('ui_off', 'Screens', 'do', 'grey out {n:uiitem}', 'enableUi($n, false);', 'It can not be used until you let it')
b('ui_color', 'Screens', 'do', 'colour {n:uiitem} {c:color=#ff6a2b}', 'setUiColor($n, $c);', '')
b('ui_picture', 'Screens', 'do', 'show picture {p:picture} in {n:uiitem}', 'setUiPicture($n, $p);', 'One of your imported pictures')
b('ui_move', 'Screens', 'do', 'move {n:uiitem} to x {x:num=0} y {y:num=0}', 'moveUi($n, $x, $y);', 'Measured from where it is pinned')
b('ui_animate', 'Screens', 'do', 'make {n:uiitem} {a:menu:pop|shake|jump|flash}', 'animateUi($n, "$a");', '')
b('go_start', 'Screens', 'end', 'back to the start of the game', 'goToStart();', 'The first scene, with the screens that open there')

// ---- camera
b('camera_view', 'Camera', 'do', 'use {v:menu:third|first|top|side} person camera', 'cameraView("$v");', '')
b('camera_follow', 'Camera', 'do', 'camera follows {o:obj=self} from {d:num=7} metres', 'cameraFollow($o, $d);', '')
b('camera_from', 'Camera', 'do', 'put the camera at {p:vec=0,8,12} looking at {t:vec=0,0,0}', 'cameraFrom($p, $t);', '')
b('camera_reset', 'Camera', 'do', 'camera back to normal', 'cameraReset();', '')
b('camera_shake', 'Camera', 'do', 'shake the camera by {s:num=0.5} for {t:num=0.4} seconds', 'cameraShake($s, $t);', '')
b('camera_zoom', 'Camera', 'do', 'set camera angle to {a:num=60} degrees', 'cameraZoom($a);', 'Smaller zooms in')

// ---- world
b('set_time', 'World', 'do', 'set time of day to {h:num=18}', 'setTimeOfDay($h);', '0 to 24. The sun, sky and shadows follow')
b('time_of_day', 'World', 'num', 'time of day', 'timeOfDay()', '')
b('set_clouds', 'World', 'do', 'set clouds to {v:num=0.6}', 'setClouds($v);', '0 to 1')
b('set_fog', 'World', 'do', 'set fog to {v:num=0.02}', 'setFog($v);', '0 is none, 0.05 is thick')
b('set_wind', 'World', 'do', 'set wind to {v:num=1}', 'setWind($v);', '')
b('set_gravity', 'World', 'do', 'set gravity to {v:num=20}', 'setGravity($v);', '20 is normal, 3 feels like the moon')
b('set_speed', 'World', 'do', 'set game speed to {v:num=0.3}', 'setSpeed($v);', '1 is normal, 0.3 is slow motion')
b('ground_height', 'World', 'num', 'ground height at x {x:num=0} z {z:num=0}', 'groundHeight($x, $z)', '')

// ---- maths. prec: how tightly the C++ binds, so brackets only appear where needed
b('num', 'Math', 'num', '{v:number=0}', '$v', 'A number')
b('arith', 'Math', 'num', '{a:num=1} {op:menu:+|-|×|÷} {b:num=1}', 'arith', '', 0)
b('random', 'Math', 'num', 'random from {a:num=1} to {b:num=10}', 'random($a, $b)', 'Can be a fraction')
b('random_int', 'Math', 'num', 'random whole number from {a:num=1} to {b:num=6}', 'randomInt($a, $b)', 'Both ends included')
b('mod', 'Math', 'num', 'remainder of {a:num=10} ÷ {b:num=3}', 'mod($a, $b)', '')
b('round', 'Math', 'num', '{f:menu:round|floor|ceil|abs|sqrt} {a:num=2.5}', '$f($a)', '')
b('trig', 'Math', 'num', '{f:menu:sin|cos|tan} of {a:num=45} degrees', '$f(radians($a))', '')
b('minmax', 'Math', 'num', '{f:menu:smaller|bigger} of {a:num=1} and {b:num=2}', 'minmax', '')
b('clamp', 'Math', 'num', 'keep {v:num=5} between {a:num=0} and {b:num=10}', 'clamp($v, $a, $b)', '')
b('vec', 'Math', 'vec', 'x {x:num=0} y {y:num=0} z {z:num=0}', 'vec3($x, $y, $z)', 'A place or a direction')
b('vec_add', 'Math', 'vec', '{a:vec=0,0,0} {op:menu:+|-} {b:vec=0,1,0}', '$a $op $b', '', 5)
b('vec_scale', 'Math', 'vec', '{a:vec=0,1,0} × {n:num=2}', '$a * $n', '', 6)
b('compare', 'Math', 'bool', '{a:num=1} {op:menu:=|≠|<|>|≤|≥} {b:num=1}', 'compare', '', 3)
b('logic', 'Math', 'bool', '{a:bool} {op:menu:and|or} {b:bool}', 'logic', '', 0)
b('not', 'Math', 'bool', 'not {a:bool}', '!$a', '', 7)
b('bool', 'Math', 'bool', '{v:menu:true|false}', '$v', '')
b('chance', 'Math', 'bool', 'chance of {p:num=50} %', 'chance($p)', 'True that often')

// ---- text
b('text', 'Text', 'text', '“{v:words=hello}”', '$v', 'Words')
b('join', 'Text', 'text', 'join {a:any=Score: } and {b:any=1}', 'str($a) + str($b)', 'Numbers work too', 5)
b('text_num', 'Text', 'text', '{n:num=1} as text', 'str($n)', '')
b('text_equal', 'Text', 'bool', 'is {a:text=a} the same as {b:text=b}?', '$a == $b', '', 3)
b('text_length', 'Text', 'num', 'letters in {a:text=hello}', '$a.length()', '')
b('print', 'Text', 'do', 'print {t:any=hello} to the console', 'print($t);', 'For finding out what your script does')

// ---- variables. The toolbox lists them per variable; these are the shapes.
for (const [t, type, name] of [['num', 'num', 'number'], ['text', 'text', 'text'], ['obj', 'obj', 'object']] as const) {
  b(`var_${t}`, 'Variables', type, `{v:var:${t}}`, '$v', `A ${name} that has a name`)
  b(`var_set_${t}`, 'Variables', 'do', `set {v:var:${t}} to {x:${t}${t === 'num' ? '=0' : t === 'text' ? '=hi' : '=self'}}`, '$v = $x;', '')
}
b('var_change', 'Variables', 'do', 'change {v:var:num} by {x:num=1}', '$v += $x;', '')
b('list_add', 'Variables', 'do', 'add {x:num=1} to list {v:var:list}', '$v.push_back($x);', '')
b('list_clear', 'Variables', 'do', 'empty list {v:var:list}', '$v.clear();', '')
b('list_set', 'Variables', 'do', 'set item {i:num=1} of {v:var:list} to {x:num=0}', '$v[int($i) - 1] = $x;', 'The first item is 1')
b('list_get', 'Variables', 'num', 'item {i:num=1} of {v:var:list}', '$v[int($i) - 1]', 'The first item is 1')
b('list_size', 'Variables', 'num', 'length of {v:var:list}', '$v.size()', '')

// ---- functions
b('func', 'Functions', 'hat', 'to {n:menu_text=celebrate} with {p:menu_text=} ', 'func $n $p', 'Your own block. Write names after "with", such as: size, speed')
b('param', 'Functions', 'num', 'input {n:menu_text=size}', '$n', 'A value given to your own block')
b('call', 'Functions', 'do', 'do {n:func}  {a:num}  {b:num}  {c:num}', 'call', 'Runs one of your own blocks. Fill only the slots it needs')

export const DEFS = defs
export const DEF = new Map(defs.map((d) => [d.type, d]))
