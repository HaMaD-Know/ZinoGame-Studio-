# Zino Studio for PC

`Zino Studio.exe` is the whole engine and editor in one file for 64-bit Windows 10 and 11. There is nothing to install: put it where you like and double-click it.

The engine is the C++ program itself. It draws with your graphics card through OpenGL 4.1 and runs physics, sound and everything else directly on your computer instead of inside a browser. The editor around the picture is the same one as on the web, shown by WebView2, a part of Windows 11 that also comes with Microsoft Edge on Windows 10. Without it, the Studio opens in Edge or your usual browser and still uses the native engine.

**The first start.** Windows shows a blue warning for programs from makers it doesn't know: choose **More info**, then **Run anyway**.

## Your games are files

Every game is one `.zino` file in `Documents\Zino Games`. The file is named after the game and is renamed with it. The Studio saves by itself, also when you close the window.

- **Open a .zino file** opens a game from anywhere on your computer. Changes go back into that same file. You can also drag a `.zino` file onto the program.
- **Games folder** shows the files in Explorer.
- **Delete** moves the file to the Recycle Bin. A game from another folder only leaves the list; its file stays.
- The first time you change a game after starting the Studio, a copy of how it was goes to `%LOCALAPPDATA%\Zino Studio\backups`. The newest 40 copies are kept.

Settings and the signing keys for Android apps are in `%LOCALAPPDATA%\Zino Studio\settings.json`. Keep a copy if you publish apps.

## Playing

**Play** runs the game inside the editor. The button next to it opens the game in its own window, exactly as an exported `.exe` runs it. **F11** switches the Studio to the whole screen and back.

**Export game** asks where to put the file. [Exporting games](apps.md)

## Building it

On Linux, with the web version built first:

```sh
cd studio && npm run build && cd ..
cmake -B build/windows -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/windows.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/windows
node tools/studio_pack.mjs build/windows/zino_studio.exe "build/Zino Studio.exe" build/windows/WebView2Loader.dll
```

The same program runs on Linux, in a window of an installed Chromium or Chrome:

```sh
cmake --build build/native
node tools/studio_pack.mjs build/native/zino_studio build/zino-studio
```

While working on the editor, `build/native/zino_studio --pages studio/dist` takes the pages from that folder. The first lines of `engine/studio/main.cpp` show all options.

## How it works

The program answers the editor through a small server that only this computer can reach. Its address contains a secret that changes at every start, and it refuses other websites. The engine has its own thread and its own OpenGL context; finished pictures reach the editor through memory both share, or as plain bytes where that isn't possible.

## Tests

```sh
node studio/test/pc.mjs             # files, saving, windows, the server
PC=1 node studio/test/browser.mjs   # every editor check, with the native engine
```

Both need a display; `Xvfb` is enough. With `ZINO_WINE=folder` they run `build/Zino Studio.exe` in Wine instead.
