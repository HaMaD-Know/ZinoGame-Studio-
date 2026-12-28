#!/bin/bash
# Builds the Android app that the Studio turns into games: tools/android_shell.sh OUT.apk   (needs ANDROID_HOME and a JDK)
set -e
sdk=${ANDROID_HOME:-/opt/zt/android} src=$(cd "$(dirname "$0")/../studio/src/app/android/app/src/main" && pwd) out=$(realpath -m "$1") tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
bin=$(ls -d "$sdk"/build-tools/* | tail -1) jar=$(ls -d "$sdk"/platforms/*/android.jar | tail -1)
cp -r "$src/res" "$tmp/res"
mkdir -p "$tmp/res/mipmap-xxxhdpi" "$tmp/classes"
python3 - "$src/AndroidManifest.xml" "$tmp" <<'P'
import struct, sys, zlib
src, tmp = sys.argv[1:]
m = open(src).read().replace('<manifest ', '<manifest package="app.zino.placeholder" android:versionCode="1" android:versionName="zino.version" ', 1)
for a, b in (('"@string/app_name"', '"zino.label"'), ('".MainActivity"', '"app.zino.shell.MainActivity"'), ('%ANDROID_ORIENTATION%', 'fullUser')):
    assert a in m, a
    m = m.replace(a, b)
open(tmp + "/AndroidManifest.xml", "w").write(m)
v = tmp + "/res/values/values.xml"
t = open(v).read().replace("%NAME%", "Game").replace("%COLOR%", "#1d1622")
open(v, "w").write(t)
part = lambda k, d: struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
open(tmp + "/res/mipmap-xxxhdpi/icon_front.png", "wb").write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(b"\0\0\0\0")) + part(b"IEND", b""))
P
"$bin/aapt2" compile --dir "$tmp/res" -o "$tmp/res.zip"
"$bin/aapt2" link -o "$tmp/base.apk" -I "$jar" --manifest "$tmp/AndroidManifest.xml" --custom-package app.zino.shell --java "$tmp/gen" --min-sdk-version 26 --target-sdk-version 36 "$tmp/res.zip"
javac -nowarn --release 17 -cp "$jar" -d "$tmp/classes" $(find "$src/java" "$tmp/gen" -name '*.java')
"$bin/d8" --release --min-api 26 --lib "$jar" --output "$tmp" $(find "$tmp/classes" -name '*.class')
(cd "$tmp" && zip -q base.apk classes.dex)
cp "$tmp/base.apk" "$out"
