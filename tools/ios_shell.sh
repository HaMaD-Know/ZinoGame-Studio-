#!/bin/bash
# Builds the iPhone and iPad program that the Studio puts into .ipa files: tools/ios_shell.sh OUT   (needs clang and lld 18; no Mac)
set -e
here=$(cd "$(dirname "$0")/ios" && pwd) out=$(realpath -m "$1") tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
stub() {  # name, place on the phone, symbols, classes: what the linker has to know of a library
  printf -- '--- !tapi-tbd\ntbd-version: 4\ntargets: [ arm64-ios ]\ninstall-name: "%s"\ncurrent-version: 1\ncompatibility-version: 1\nexports:\n  - targets: [ arm64-ios ]\n    symbols: [ %s ]\n    objc-classes: [ %s ]\n...\n' "$2" "$3" "$4" > "$tmp/$1.tbd"
}
stub System /usr/lib/libSystem.B.dylib "dyld_stub_binder, __NSConcreteStackBlock, __NSConcreteGlobalBlock, _memcpy, _memset, ___stack_chk_fail, ___stack_chk_guard" ""
stub objc /usr/lib/libobjc.A.dylib "$(for s in msgSend msgSendSuper2 getClass alloc alloc_init opt_new opt_class retain release autorelease retainAutorelease storeStrong retainAutoreleasedReturnValue autoreleaseReturnValue retainAutoreleaseReturnValue unsafeClaimAutoreleasedReturnValue autoreleasePoolPush autoreleasePoolPop; do printf '_objc_%s, ' $s; done) __objc_empty_cache" "NSObject"
stub CoreFoundation /System/Library/Frameworks/CoreFoundation.framework/CoreFoundation "___CFConstantStringClassReference" ""
stub Foundation /System/Library/Frameworks/Foundation.framework/Foundation "_NSTemporaryDirectory" ""
stub UIKit /System/Library/Frameworks/UIKit.framework/UIKit "_UIApplicationMain" "UIViewController"
stub WebKit /System/Library/Frameworks/WebKit.framework/WebKit "" ""
sed -i 's/, *\]/ ]/; s/,  *__objc/, __objc/' "$tmp"/*.tbd
clang-18 -target arm64-apple-ios15.0 -Os -fobjc-arc -fno-stack-protector -Wall -Wno-objc-root-class -Wno-incomplete-implementation -c "$here/shell.m" -o "$tmp/shell.o"
ld64.lld-18 -arch arm64 -platform_version ios 15.0 18.0 -o "$out" "$tmp/shell.o" "$tmp"/{System,objc,CoreFoundation,Foundation,UIKit,WebKit}.tbd -adhoc_codesign -dead_strip -x
