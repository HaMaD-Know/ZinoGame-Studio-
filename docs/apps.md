# Making apps

## From the Studio

Open the menu at the top left and choose **Export as app**. Give it an icon, an App ID such as `com.yourname.coinisland`, and a version. You get a zip with

- `game`: the game itself, shared by both apps
- `android`: a project for Android Studio
- `ios`: a project for Xcode, for iPhone and iPad
- `.github/workflows/apps.yml`: builds both on GitHub, for people without a Mac or Android Studio
- `README.md`: how to install the app on your own device and how to put it in the stores

Publishing needs your own store accounts: Google Play (25 US dollars once) and the Apple Developer Program (99 US dollars a year). Signing for iPhone and iPad always needs an Apple account.

## Without a store

**Export as website** makes a site that can be installed. Put it on any host that uses `https`, open it on the device, and choose **Share > Add to Home Screen** on an iPad or iPhone, or **Install app** in Chrome. After the first start it works without internet.

## The Studio itself as an app

```sh
cd studio
npm run app -- com.yourname.studio     # writes build/studio-app
```

## How the apps work

Each app is one small source file that shows the game full screen in the system's own web view: `studio/src/app/android/.../MainActivity.java` and `studio/src/app/ios/Game/Game.swift`. All files come from inside the app. The page finds `window.zinoApp`, with which it keeps saved values and hands files to the person playing.
