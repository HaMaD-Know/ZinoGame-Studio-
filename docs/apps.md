# Exporting games

Open the menu at the top left and choose **Export game**. Pick where it should run:

| | File | What to do with it |
|---|---|---|
| **Website** | `.zip` | Unpack it on any web host. With `https`, people can install it from the browser and play without internet. |
| **Windows** | `.exe` | One program for 64-bit Windows 10 and 11 with OpenGL 4.1. Nothing to install. F11 switches to the whole screen. |
| **Android** | `.apk` | Open it on a phone or tablet with Android 8 or newer. Android asks once whether to allow apps from this source. |
| **iPhone, iPad** | `.ipa` | Has to be signed with an Apple account before a device accepts it, see below. |
| **App stores** | `.zip` | Projects for Android Studio and Xcode, for Google Play and the App Store. |

Everything is made in the browser; nothing is sent anywhere. If you use the Studio inside Claude, the `.exe`, `.apk` or `.ipa` may arrive in a zip.

**Windows** shows a blue warning for programs from makers it doesn't know: choose **More info**, then **Run anyway**. Signing the file with a code signing certificate makes the warning rarer, and it goes away as more people run your game.

**Android** only accepts an update that carries the same signature as the first version. The Studio makes a key for each App ID and keeps it in your browser. Choose **Save signing key** and keep that file somewhere safe and private.

**iPhone and iPad.** Apple only runs signed apps. [Sideloadly](https://sideloadly.io) (Windows, Mac) and [AltStore](https://altstore.io) sign an `.ipa` with your Apple account and install it. With a free account the app stops after 7 days and has to be installed again; the Apple Developer Program costs 99 US dollars a year.

**Stores.** Google Play takes an `.aab` file and Apple takes uploads from Xcode, so use **App stores**: a zip with the game, both projects, a GitHub workflow that builds them without a Mac, and a README for each step. Google Play costs 25 US dollars once.

## The Studio itself as an app

```sh
cd studio
npm run app -- com.yourname.studio     # writes build/studio-app
```

## How the apps work

Each app is one small source file that shows the game full screen in the system's own web view: `studio/src/app/android/.../MainActivity.java` and `studio/src/app/ios/Game/Game.swift`. All files come from inside the app. The page finds `window.zinoApp`, with which it keeps saved values and hands files to the person playing.

The ready-made programs behind `.exe`, `.apk` and `.ipa` are in `studio/public/shells`. The Studio fills in name, icon, version and game, and signs Android apps itself (`studio/src/shells.ts`, `apk.ts`, `ipa.ts`). After changing the engine or a shell, build them again:

```sh
cmake -B build/windows -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/windows.cmake -DCMAKE_BUILD_TYPE=Release   # needs g++-mingw-w64-x86-64-posix
ninja -C build/windows zino_player && node tools/shells.mjs windows build/windows/zino_player.exe
tools/android_shell.sh build/android.apk && node tools/shells.mjs android build/android.apk            # needs the Android SDK and a JDK
tools/ios_shell.sh build/ios && node tools/shells.mjs ios build/ios                                    # needs clang and lld 18
```
