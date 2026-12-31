#!/bin/bash
# Builds Venule and puts it in build/Venule.app. The signature is only for this
# computer: to give the app to others, sign it with a Developer ID.
set -eu
cd "$(dirname "$0")/../.."
app=build/Venule.app
version=$(sed -n 's/^ *version: "\(.*\)"$/\1/p' package.blood)
mkdir -p build
packaging/build.sh build/venule
rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp build/venule "$app/Contents/MacOS/venule"
# macOS finds the system's functions through another table, so this only
# takes out the names that debuggers read.
strip -N "$app/Contents/MacOS/venule"
cp packaging/macos/Venule.icns LICENSE THIRD_PARTY_LICENSES \
    "$app/Contents/Resources/"
sed "s/VERSION/$version/" packaging/macos/Info.plist > "$app/Contents/Info.plist"
codesign --force --sign - "$app"
echo "Made $app"
