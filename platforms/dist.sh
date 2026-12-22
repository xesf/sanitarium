#!/bin/sh
# dist.sh - builds and packages the game for release, into dist/:
#
#   sanitarium-macos-<version>.zip      Sanitarium.app (on a Mac only)
#   sanitarium-linux-<version>.zip      the program and its launcher (Docker)
#   sanitarium-windows-<version>.zip    64 and 32 bit (mingw-w64)
#   sanitarium-android-<version>.apk    (Android SDK and NDK)
#   sanitarium-ios-<version>.ipa        not signed (on a Mac with Xcode)
#   sanitarium-vita-<version>.vpk       (VitaSDK)
#
# The last two come with a -README.txt that says how to install them.
#
#   sh platforms/dist.sh [platform...]     (default: all but the Vita)
#
# The packages always carry our own icon: a build next to the game's data
# would cut its icon from the game's art, which is never given out. It
# stops at the first failure.
set -eu
cd "$(dirname "$0")/.."
VERSION=$(cat VERSION)
ROOT=$(pwd)
export WINDOWS_ICON=default ANDROID_ICON=default
mkdir -p dist

# package NAME FILE...: zips the files in a folder, with the documents.
package() {
    name=$1
    shift
    stage=build/dist/$name
    rm -rf "$stage"
    mkdir -p "$stage/sanitarium"
    for f in "$@"; do
        cp -R "$f" "$stage/sanitarium/"
    done
    cp LICENSE CHANGELOG.md "platforms/$name/README.txt" "$stage/sanitarium/"
    if [ "$name" = windows ]; then
        sed 's/$/\r/' "platforms/$name/README.txt" > "$stage/sanitarium/README.txt"
    fi
    zip=dist/sanitarium-$name-$VERSION.zip
    rm -f "$zip"
    (cd "$stage" && zip -qryX "$ROOT/$zip" sanitarium)
}

for p in ${*:-macos linux windows android ios}; do
    case $p in
    macos)
        make app MACOS_ARCHS="arm64 x86_64"
        package macos build/macos/Sanitarium.app ;;
    linux)
        make linux
        package linux build/linux/sanitarium platforms/linux/sanitarium.sh ;;
    windows)
        make windows windows32 WINDOWS_ICON=default
        package windows build/windows/sanitarium.exe build/windows/sanitarium-x86.exe ;;
    android)
        make android
        cp build/android/sanitarium.apk "dist/sanitarium-android-$VERSION.apk" ;;
    ios)
        make ios
        cp build/ios/sanitarium.ipa "dist/sanitarium-ios-$VERSION.ipa"
        cp platforms/ios/README.txt "dist/sanitarium-ios-$VERSION-README.txt" ;;
    vita)
        make vita
        cp build/vita/sanitarium.vpk "dist/sanitarium-vita-$VERSION.vpk"
        sed "s/VERSION/$VERSION/" platforms/vita/README.txt > "dist/sanitarium-vita-$VERSION-README.txt" ;;
    *)
        echo "unknown platform $p" >&2
        exit 2 ;;
    esac
done
ls -la dist
