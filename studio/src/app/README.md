# %NAME% as an app

One game, two apps. Both show the same files from the `game` folder and work without internet.

- `android`: a project for Android Studio
- `ios`: a project for Xcode, for iPhone and iPad
- `.github/workflows/apps.yml`: builds both on GitHub

## Android

**On your own device.** Open the `android` folder in Android Studio, connect the phone or tablet and press Run.

**Google Play.** You need a Google Play developer account. It costs 25 US dollars once.

1. In Android Studio choose **Build > Generate Signed App Bundle** and let it make a key. Keep that key: every update needs the same one.
2. Upload the `.aab` file it makes in the [Play Console](https://play.google.com/console).

To sign from the command line or on GitHub instead, put a file `android/keystore.properties` with `storeFile`, `storePassword`, `keyAlias` and `keyPassword` there. Never share that file.

## iPhone and iPad

You need a Mac with Xcode 16 or newer.

**On your own device.** Open `ios/Game.xcodeproj`. Under **Signing & Capabilities** choose your Apple account as the team, connect the iPad and press Run. A free Apple account works, but the app stops opening after 7 days and has to be installed again.

**App Store.** You need the Apple Developer Program. It costs 99 US dollars a year. In Xcode choose **Product > Archive**, then **Distribute App**.

## No Mac?

Put this folder in a repository on GitHub, open the **Actions** tab, choose **Build apps** and press **Run workflow**. It makes an `.apk` that Android devices can install, and an `.ipa` for iPhone and iPad. The `.ipa` is not signed, and an iPad only opens apps that are signed with an Apple account.

## Next version

Export the game again and replace the `game` folder. Then raise the version: `versionCode` and `versionName` in `android/app/build.gradle`, `CURRENT_PROJECT_VERSION` and `MARKETING_VERSION` in Xcode.
