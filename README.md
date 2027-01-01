# Zino

A 3D game engine with its own renderer, a scene editor, block coding and C++ scripting. It runs in the browser, on iPad and as a [Windows program](docs/pc.md).

![800 Rush](games/rush.jpg)

![800 Rush, hills and city](games/rush-tracks.jpg)

**800 Rush** is an arcade racing game: eight little cars, three tracks, drifting, nitro, a garage with paint and tuning, a championship, a time trial against your own ghost, and a [3-day challenge](docs/challenge.md) with ranks for everyone and an admin page that replays every drive. Its scripts and tracks are in `studio/games/rush`.

| | |
|---|---|
| ![Coin Island](games/island.jpg) | ![Dune Racer](games/racer.jpg) |
| ![Crash Lab](games/playground.jpg) | ![Neon Climb](games/obby.jpg) |

These five games come with the Studio. Every picture is the engine's own output.

## What is in it

**Graphics.** The renderer and all shaders are written for this engine. It uses deferred physically based shading, cascaded sun shadows and shadowed lamps, many small lights, a scattering sky with volumetric clouds, light shafts and fog, screen-space reflections and ambient occlusion, temporal anti-aliasing, bloom, depth of field, water, wind-blown grass, particles and 21 procedural materials. You can write your own surface shaders in the Studio.

**Ray tracing.** One switch per scene traces reflections and bounced light through the real geometry, also for things outside the picture. Photo mode follows complete light paths and saves the result as a picture. [How it works](docs/graphics.md#ray-tracing)

**Animation.** A timeline with keys, easing and events moves objects, colours, lamps and the limbs of a bot. Animations play from blocks and C++.

**Physics.** [Jolt](https://github.com/jrouwe/JoltPhysics) drives rigid bodies, walking characters, cars and trigger zones.

**Roads and arcade racing.** Type a few points and get a road with kerbs, barriers, bridges and tunnels; the ground bends to meet it. Arcade cars drift, boost, jump and slipstream, and computer drivers race them. Scripts can draw their own menus and dials. [How to use them](docs/scripting.md#roads-and-arcade-cars)

**Touch.** Phones and tablets get arrows, pedals or a joystick and big buttons, and every player can move, size and swap them. [More](docs/scripting.md#touch-controls)

**UI maker.** Menus, score displays, pause and win screens are put together by dragging text, buttons, pictures, bars, dials, switches and sliders into place. They keep to their corners on every display, have six ready-made styles and animations, and most need no code. Blocks and C++ can change everything on them. [More](docs/scripting.md#screens)

**Block coding.** 171 blocks snap together. They write real C++, which you can read next to the blocks and take over by hand at any time.

**C++.** Scripts are C++ with 232 engine functions. In the Studio they compile the moment you type, with mistakes marked on the line. For a desktop release the same scripts go through your normal C++ compiler. [Scripting guide](docs/scripting.md)

**Studio.** Place, move, turn, size and sculpt objects, import models (`.glb`), pictures and sounds, undo anything, and play inside the editor. It works with a mouse, on a tablet and on a phone. Games save in the browser, save as one `.zino` file, or export as a website, a Windows `.exe`, an Android `.apk` or an iPhone and iPad `.ipa`.

**On a PC.** `Zino Studio.exe` is the editor with the engine as native C++: one file, nothing to install, and games are ordinary files on your disk. [Zino Studio for PC](docs/pc.md)

**Exports.** Every file is made in the browser, without other tools: `.exe` and `.apk` run as they are, an `.ipa` needs your Apple signature. For the stores, the Studio writes projects for Android Studio and Xcode. [Exporting games](docs/apps.md)

## Start the Studio

You need CMake 3.24, Ninja, Node 22 and the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html) (tested with 4.0.23).

```sh
emcmake cmake -B build/web -G Ninja
cmake --build build/web          # writes studio/public/engine
cd studio
npm install
npm run dev                      # open the address it prints
```

`npm run build` puts the finished site in `studio/dist`. Any static web host can serve it.

## Play a game on the desktop

```sh
cmake -B build/native -G Ninja
cmake --build build/native
build/native/zino_player games/island.zino
```

To turn a game's scripts into machine code, name the game when you configure. This builds `zino_game` as well:

```sh
cmake -B build/native -G Ninja -DZINO_GAME=$PWD/games/racer.zino
```

`zino_player` can also take pictures without opening a window (`--screenshot`), press keys and drive by itself for them (`--play`), print the script header (`--header`) and list every function (`--api`). The first lines of `engine/platform/native_main.cpp` show all options.

## Tests

```sh
ctest --test-dir build/native    # engine, physics, scripts, and 25 simulated seconds of each sample game
cd studio && npm test            # every block must compile in the real engine
npm run build && npm run test:browser   # the Studio in Chromium: editing, code, animation, photo mode, exports and all five games
node test/pc.mjs                 # Zino Studio for PC; more in docs/pc.md
```

## Where things are

| Folder | Contents |
|---|---|
| `engine/render`, `engine/shaders`, `engine/gfx` | Renderer, shaders and the thin OpenGL layer. [How a frame is drawn](docs/graphics.md) |
| `engine/script` | The C++ compiler and virtual machine for scripts |
| `engine/physics`, `engine/audio` | Jolt wrapper; mixer, synthesised sounds and music |
| `engine/scene`, `engine/runtime` | Project files, game world, players, cars, cameras, viewport tools |
| `engine/platform` | Entry points for browser and desktop |
| `engine/studio` | Zino Studio for PC: window, files and the link to the editor |
| `studio` | The editor (React, Blockly, CodeMirror) |
| `games` | Sample games, written by `studio/games/build.ts` |

## Limits

- Graphics use WebGL 2 in the browser and OpenGL 4.1 on the desktop, which can't reach the ray tracing units of a graphics card. Ray tracing runs in ordinary shaders instead and needs a strong graphics card.
- Scripts can use a large part of C++ but not all of it: no pointers, templates of your own or inheritance.
- Games are single player.
- The Android app needs Android 8 or newer, the iPhone and iPad app iOS 16 or newer.

## Code by others

Jolt Physics (MIT), GLFW (zlib), Microsoft's WebView2 loader ([BSD](engine/studio/WebView2-LICENSE.txt)), stb (public domain), cgltf (MIT), miniaudio (public domain), Blockly (Apache 2.0), CodeMirror, React, zustand and fflate (MIT), and the Rubik typeface (Open Font License).
