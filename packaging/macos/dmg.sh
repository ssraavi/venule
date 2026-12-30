#!/bin/bash
# Builds build/Venule.app with bundle.sh, then puts it in
# build/Venule-VERSION.dmg with a link to Applications to drag it to. Like the
# app, the image is only signed for this computer.
set -eu
if [ "$(uname -s)" != "Darwin" ]; then
    echo "dmg.sh makes a Mac disk image, so it runs only on macOS." >&2
    exit 1
fi
cd "$(dirname "$0")/../.."
packaging/macos/bundle.sh
version=$(sed -n 's/^ *version: "\(.*\)"$/\1/p' package.blood)
dmg="build/Venule-$version.dmg"
stage=build/dmg
rm -rf "$stage"
mkdir -p "$stage"
cp -R build/Venule.app "$stage/"
ln -s /Applications "$stage/Applications"
hdiutil create -volname Venule -srcfolder "$stage" -ov -format UDZO "$dmg"
rm -rf "$stage"
echo "Made $dmg"
