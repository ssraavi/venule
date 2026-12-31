#!/bin/bash
# Makes a .deb, an .rpm and an .AppImage from a built Venule, in build/.
# Usage: packaging/linux/pack.sh FOLDER
#
# FOLDER holds what a release has: venule, built with packaging/build.sh and
# its rpath set to $ORIGIN, libwgpu_native.so, LICENSE and
# THIRD_PARTY_LICENSES. The .deb needs dpkg-deb, the .rpm rpmbuild with zstd
# and the .AppImage appimagetool with mksquashfs. A package whose tool is
# missing is left out, and the script says so.
set -eu
cd "$(dirname "$0")/../.."
from=$(realpath "$1")
version=$(sed -n 's/^ *version: "\(.*\)"$/\1/p' package.blood)
out=$PWD/build
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$out"

for f in venule libwgpu_native.so LICENSE THIRD_PARTY_LICENSES; do
    [ -f "$from/$f" ] || { echo "$from has no $f" >&2; exit 2; }
done

# The 256 px picture of the Mac icon, which holds it as a PNG.
icon() {
    python3 -I - packaging/macos/Venule.icns "$1" <<'PY'
import sys
data = open(sys.argv[1], 'rb').read()
at = 8
while at < len(data):
    kind, size = data[at:at + 4], int.from_bytes(data[at + 4:at + 8], 'big')
    if kind == b'ic08':
        open(sys.argv[2], 'wb').write(data[at + 8:at + size])
        break
    at += size
else:
    sys.exit('no 256 px picture in the icon')
PY
}

desktop() {
    cat <<'DESKTOP'
[Desktop Entry]
Type=Application
Name=Venule
Comment=Send API requests and test them
Exec=venule
Icon=venule
Terminal=false
Categories=Development;Network;
DESKTOP
}

# The files as they are installed: the program and its graphics library in
# /usr/lib/venule, which finds the library beside itself.
root=$work/root
mkdir -p "$root/usr/lib/venule" "$root/usr/bin" \
    "$root/usr/share/applications" \
    "$root/usr/share/icons/hicolor/256x256/apps" \
    "$root/usr/share/doc/venule"
install -m 755 "$from/venule" "$root/usr/lib/venule/venule"
install -m 644 "$from/libwgpu_native.so" "$root/usr/lib/venule/"
ln -s ../lib/venule/venule "$root/usr/bin/venule"
desktop > "$root/usr/share/applications/venule.desktop"
icon "$root/usr/share/icons/hicolor/256x256/apps/venule.png"
install -m 644 "$from/LICENSE" "$root/usr/share/doc/venule/copyright"
install -m 644 "$from/THIRD_PARTY_LICENSES" "$root/usr/share/doc/venule/"

# What the program calls at run time, beside the libraries that it links.
deb_needs="curl, zenity, libvulkan1, mesa-vulkan-drivers | vulkan-icd"
deb_needs="$deb_needs, libsqlite3-0, libc6, libgcc-s1, libwayland-client0"
deb_needs="$deb_needs, libxkbcommon0, libxcb1, libxcb-randr0, libharfbuzz0b"
deb_needs="$deb_needs, libfontconfig1, libfreetype6"
deb_wants="libsecret-tools, openssl"

if command -v dpkg-deb > /dev/null; then
    deb=$work/deb
    cp -a "$root" "$deb"
    mkdir -p "$deb/DEBIAN"
    size=$(du -sk "$deb/usr" | cut -f1)
    cat > "$deb/DEBIAN/control" <<CONTROL
Package: venule
Version: $version
Architecture: amd64
Maintainer: SSR <jraavis@gmail.com>
Installed-Size: $size
Depends: $deb_needs
Recommends: $deb_wants
Section: devel
Priority: optional
Homepage: https://github.com/ssraavi/venule
Description: Desktop API client
 Sends HTTP, GraphQL, WebSocket and gRPC requests, keeps them in
 collections, and runs scripts and tests on the replies.
CONTROL
    dpkg-deb --root-owner-group -Zxz -z9 --build "$deb" \
        "$out/venule_${version}_amd64.deb" > /dev/null
    echo "Made build/venule_${version}_amd64.deb"
else
    echo "Left out the .deb: dpkg-deb is missing" >&2
fi

if command -v rpmbuild > /dev/null; then
    mkdir -p "$work/rpm"/{BUILD,RPMS,SPECS,SOURCES}
    cat > "$work/rpm/SPECS/venule.spec" <<SPEC
Name: venule
Version: $version
Release: 1
Summary: Desktop API client
License: MIT
URL: https://github.com/ssraavi/venule
Requires: curl, zenity, vulkan-loader, sqlite-libs
Recommends: libsecret, openssl
%define _binary_payload w19.zstdio
%define __strip /bin/true
%define debug_package %{nil}
# The graphics library comes with it, so nothing else provides it.
%global __requires_exclude ^libwgpu_native\\.so
%global __provides_exclude_from ^/usr/lib/venule/.*

%description
Sends HTTP, GraphQL, WebSocket and gRPC requests, keeps them in
collections, and runs scripts and tests on the replies.

%install
cp -a $root/. %{buildroot}/

%files
/usr/lib/venule
/usr/bin/venule
/usr/share/applications/venule.desktop
/usr/share/icons/hicolor/256x256/apps/venule.png
%doc /usr/share/doc/venule
SPEC
    rpmbuild --quiet --define "_topdir $work/rpm" -bb \
        "$work/rpm/SPECS/venule.spec"
    cp "$work"/rpm/RPMS/x86_64/venule-*.rpm "$out/"
    echo "Made build/$(basename "$work"/rpm/RPMS/x86_64/venule-*.rpm)"
else
    echo "Left out the .rpm: rpmbuild is missing" >&2
fi

if command -v appimagetool > /dev/null && command -v mksquashfs > /dev/null
then
    app=$work/Venule.AppDir
    cp -a "$root" "$app"
    ln -s usr/lib/venule/venule "$app/AppRun"
    desktop > "$app/venule.desktop"
    cp "$app/usr/share/icons/hicolor/256x256/apps/venule.png" "$app/"
    ARCH=x86_64 appimagetool --comp zstd \
        --mksquashfs-opt -Xcompression-level --mksquashfs-opt 22 \
        "$app" "$out/Venule-$version-x86_64.AppImage" > /dev/null
    echo "Made build/Venule-$version-x86_64.AppImage"
else
    echo "Left out the .AppImage: appimagetool or mksquashfs is missing" >&2
fi
