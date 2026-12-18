#!/usr/bin/env bash
# Builds pp-dude_<version>_amd64.deb from a staged tree (bin/pp-dude + share/pp-dude/assets).
# Usage: build_deb.sh <stage-dir> <version X.Y.Z> <out-dir>
set -euo pipefail

[[ $# -eq 3 ]] || { echo "usage: $0 <stage-dir> <version> <out-dir>" >&2; exit 2; }
stage="$(cd "$1" && pwd)"
version="$2"
out="$3"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo="$(cd "$here/../.." && pwd)"

[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "version must be X.Y.Z: $version" >&2; exit 2; }
[[ -x "$stage/bin/pp-dude" && -d "$stage/share/pp-dude/assets" ]] || {
  echo "stage must hold bin/pp-dude and share/pp-dude/assets: $stage" >&2
  exit 2
}

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
root="$work/pkg"

# The binary finds its assets at ../share/pp-dude/assets relative to its own (resolved) path, so the app lives
# in one private tree and /usr/bin only gets a symlink.
lib="$root/usr/lib/pp-dude"
install -D -m 755 "$stage/bin/pp-dude" "$lib/bin/pp-dude"
mkdir -p "$lib/share"
cp -r "$stage/share/pp-dude" "$lib/share/pp-dude"
mkdir -p "$root/usr/bin"
ln -s ../lib/pp-dude/bin/pp-dude "$root/usr/bin/pp-dude"
install -D -m 644 "$here/pp-dude.desktop" "$root/usr/share/applications/pp-dude.desktop"
install -D -m 644 "$repo/assets/branding/app-icon.png" "$root/usr/share/icons/hicolor/1024x1024/apps/pp-dude.png"
install -D -m 644 "$repo/LICENSE" "$root/usr/share/doc/pp-dude/copyright"
find "$root" -type d -exec chmod 755 {} +
find "$lib/share" -type f -exec chmod 644 {} +

# Shared-library dependencies come from the binary's actual linkage; dpkg-shlibdeps wants a debian/control to read.
mkdir -p "$work/debian"
printf 'Source: pp-dude\n\nPackage: pp-dude\nArchitecture: amd64\n' >"$work/debian/control"
depends="$(cd "$work" && dpkg-shlibdeps -O -e "$lib/bin/pp-dude" 2>/dev/null | sed -n 's/^shlibs:Depends=//p')"
[[ -n "$depends" ]] || { echo "dpkg-shlibdeps found no dependencies" >&2; exit 1; }

size_kb="$(du -sk --exclude=DEBIAN "$root" | cut -f1)"
mkdir -p "$root/DEBIAN"
# SDL loads the audio backends and the tray library at run time, so they are recommendations, not linkage.
cat >"$root/DEBIAN/control" <<CONTROL
Package: pp-dude
Version: ${version}
Architecture: amd64
Section: net
Priority: optional
Maintainer: People Post <noreply@users.noreply.github.com>
Installed-Size: ${size_kb}
Depends: ${depends}
Recommends: libayatana-appindicator3-1, libpulse0 | pipewire-pulse, libasound2t64 | libasound2
Homepage: https://github.com/people-post/pp-dude
Description: PP Dude, a peer-to-peer messenger
 Desktop client with messaging and voice and video calls.
CONTROL

mkdir -p "$out"
deb="$out/pp-dude_${version}_amd64.deb"
dpkg-deb --root-owner-group --build "$root" "$deb" >/dev/null
echo "$deb"
