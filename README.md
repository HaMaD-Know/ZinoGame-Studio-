# Zino

A 3D game engine with its own renderer, a scene editor, block coding and C++ scripting. It runs in the browser, on iPad and as a desktop program.

| | |
|---|---|
| ![Coin Island](games/island.jpg) | ![Dune Racer](games/racer.jpg) |
| ![Crash Lab](games/playground.jpg) | ![Neon Climb](games/obby.jpg) |

These four games come with the Studio. Every picture is the engine's own output.

## What is in it

**Graphics.** The renderer and all shaders are written for this engine. It uses deferred physically based shading, cascaded sun shadows and shadowed lamps, many small lights, a scattering sky with volumetric clouds, light shafts and fog, screen-space reflections and ambient occlusion, temporal anti-aliasing, bloom, depth of field, water, wind-blown grass, particles and 22 procedural materials. You can write your own surface shaders in the Studio.

**Physics.** [Jolt](https://github.com/jrouwe/JoltPhysics) drives rigid bodies, walking characters, cars and trigger zones.

**Block coding.** About 150 blocks snap together. They write real C++, which you can read next to the blocks and take over by hand at any time.

**C++.** Scripts are C++ with 165 engine functions. In the Studio they compile the moment you type, with mistakes marked on the line. For a desktop release the same scripts go through your normal C++ compiler. [Scripting guide](docs/scripting.md)

**Studio.** Place, move, turn, size and sculpt objects, import models (`.glb`), pictures and sounds, undo anything, and play inside the editor. It works with a mouse, on a tablet and on a phone. Games save in the browser, export as one `.zino` file, or export as a small website you can put on any host.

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

`zino_player` can also take pictures without opening a window (`--screenshot`), print the script header (`--header`) and list every function (`--api`). The first lines of `engine/platform/native_main.cpp` show all options.

## Tests

```sh
ctest --test-dir build/native    # engine, physics, scripts, and 25 simulated seconds of each sample game
cd studio && npm test            # every block must compile in the real engine
npm run build && npm run test:browser   # the Studio in Chromium: editing, code, export and all four games
```

## Where things are

| Folder | Contents |
|---|---|
| `engine/render`, `engine/shaders`, `engine/gfx` | Renderer, shaders and the thin OpenGL layer. [How a frame is drawn](docs/graphics.md) |
| `engine/script` | The C++ compiler and virtual machine for scripts |
| `engine/physics`, `engine/audio` | Jolt wrapper; mixer, synthesised sounds and music |
| `engine/scene`, `engine/runtime` | Project files, game world, players, cars, cameras, viewport tools |
| `engine/platform` | Entry points for browser and desktop |
| `studio` | The editor (React, Blockly, CodeMirror) |
| `games` | Sample games, written by `studio/games/build.ts` |

## Limits

- Graphics use WebGL 2 in the browser and OpenGL 4.1 on the desktop, so there is no hardware ray tracing.
- Scripts can use a large part of C++ but not all of it: no pointers, templates of your own or inheritance.
- Games are single player.

## Code by others

Jolt Physics (MIT), GLFW (zlib), stb (public domain), cgltf (MIT), miniaudio (public domain), Blockly (Apache 2.0), CodeMirror, React, zustand and fflate (MIT), and the Rubik typeface (Open Font License).
