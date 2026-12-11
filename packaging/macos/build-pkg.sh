#!/bin/sh
# Build AudioKolektyw-<version>-macos.pkg (universal arm64 + x86_64) into ./dist.
#   packaging/macos/build-pkg.sh
# VIRGIL_BUILD_SUFFIX=-dcfix marks a patched build: AudioKolektyw-<version>-dcfix-macos.pkg,
# and Audio Kolektyw shows version <version>-dcfix.
# Optional signing / notarisation (Apple Developer ID):
#   VIRGIL_CODESIGN_ID="Developer ID Application: ..."   signs virgild + the driver
#   VIRGIL_INSTALLER_ID="Developer ID Installer: ..."    signs the .pkg
#   VIRGIL_NOTARY_PROFILE=<notarytool keychain profile> notarises and staples
#   VIRGIL_NOTARY_KEYCHAIN=<keychain file holding that profile> (optional)
# The identities must be in a keychain on the search list (for local builds:
# the login keychain); the Release workflow imports them from secrets.
set -eu
# Audio Kolektyw build number, unless the caller gives another suffix.
VIRGIL_BUILD_SUFFIX=${VIRGIL_BUILD_SUFFIX:--ak1}
export VIRGIL_BUILD_SUFFIX
cd "$(dirname "$0")/../.."
build=build-macos-release
cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Release -DVIRGIL_BUILD_TESTS=OFF \
	-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
	-DVIRGIL_VERSION_SUFFIX="${VIRGIL_BUILD_SUFFIX:-}"
cmake --build "$build" -j
version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")
label="$version${VIRGIL_BUILD_SUFFIX}"

stage=$(mktemp -d)
root="$stage/root"
support="$root/Library/Application Support/AudioKolektyw"
mkdir -p "$root/usr/local/bin" "$root/Library/Audio/Plug-Ins/HAL" \
	"$root/Library/LaunchDaemons" "$support" "$root/Applications"
cp -R "$build/Audio Kolektyw Controller.app" "$root/Applications/"
# virgild runs as root: it goes in a folder only root can write. /usr/local/bin
# often belongs to a user (Homebrew), who could then swap the daemon.
cp "$build/virgild" "$support/virgild"
cp "$build/virgil-latency-probe" "$root/usr/local/bin/"
cp -R "$build/drivers/coreaudio/AudioKolektyw.driver" "$root/Library/Audio/Plug-Ins/HAL/"
cp packaging/macos/pl.audiokolektyw.virgild.plist "$root/Library/LaunchDaemons/"
cp packaging/virgil.conf "$support/virgil.conf.default"
cp config/virgil.conf.example README.md LICENSE NOTICE.md "$support/"
install -m 755 packaging/macos/uninstall.sh "$support/uninstall.sh"
chmod 755 packaging/macos/scripts/*

if [ -n "${VIRGIL_CODESIGN_ID:-}" ]; then
	codesign --force --options runtime --timestamp -s "$VIRGIL_CODESIGN_ID" \
		"$support/virgild" "$root/usr/local/bin/virgil-latency-probe"
	codesign --force --options runtime --timestamp -s "$VIRGIL_CODESIGN_ID" \
		"$root/Library/Audio/Plug-Ins/HAL/AudioKolektyw.driver" "$root/Applications/Audio Kolektyw Controller.app"
else
	# Apple silicon refuses to load unsigned code; ad-hoc sign at least.
	codesign --force -s - "$support/virgild" "$root/usr/local/bin/virgil-latency-probe"
	codesign --force -s - "$root/Library/Audio/Plug-Ins/HAL/AudioKolektyw.driver"
	codesign --force -s - "$root/Applications/Audio Kolektyw Controller.app"
fi

# Bundles must install where the package puts them: by default pkgbuild marks
# them relocatable, and Installer would then update a copy found elsewhere
# (e.g. the portable zip in ~/Downloads) instead.
pkgbuild --analyze --root "$root" "$stage/components.plist"
i=0
while /usr/libexec/PlistBuddy -c "Print :$i" "$stage/components.plist" >/dev/null 2>&1; do
	# Not every inferred entry carries the key, so replace rather than Set.
	/usr/libexec/PlistBuddy -c "Delete :$i:BundleIsRelocatable" "$stage/components.plist" >/dev/null 2>&1 || true
	/usr/libexec/PlistBuddy -c "Add :$i:BundleIsRelocatable bool false" "$stage/components.plist"
	i=$((i + 1))
done
pkgbuild --root "$root" --scripts packaging/macos/scripts --component-plist "$stage/components.plist" \
	--identifier pl.audiokolektyw.soundcard --version "$version" --install-location / \
	--ownership recommended "$stage/virgil-component.pkg"

mkdir -p dist
out="dist/AudioKolektyw-$label-macos.pkg"
productbuild --distribution packaging/macos/distribution.xml \
	--resources packaging/macos/resources --package-path "$stage" \
	${VIRGIL_INSTALLER_ID:+--sign "$VIRGIL_INSTALLER_ID"} "$out"

if [ -n "${VIRGIL_NOTARY_PROFILE:-}" ]; then
	xcrun notarytool submit "$out" --keychain-profile "$VIRGIL_NOTARY_PROFILE" \
		${VIRGIL_NOTARY_KEYCHAIN:+--keychain "$VIRGIL_NOTARY_KEYCHAIN"} --wait
	xcrun stapler staple "$out"
fi
# Portable zip: driver + daemon + Audio Kolektyw Controller.app in one folder.
port="$stage/AudioKolektyw-$label-macos"
mkdir -p "$port"
cp "$support/virgild" "$root/usr/local/bin/virgil-latency-probe" "$port/"
cp -R "$root/Applications/Audio Kolektyw Controller.app" "$root/Library/Audio/Plug-Ins/HAL/AudioKolektyw.driver" "$port/"
cp packaging/virgil.conf "$port/virgil.conf"
cp README.md LICENSE NOTICE.md config/virgil.conf.example packaging/portable/macos/START-HERE.txt "$port/"
install -m 755 packaging/portable/macos/install-driver.command "$port/"
ditto -c -k --sequesterRsrc --keepParent "$port" "dist/AudioKolektyw-$label-macos-portable.zip"

rm -rf "$stage"
ls -l "$out" "dist/AudioKolektyw-$label-macos-portable.zip"
