#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

[ -x .venv/bin/python ] || { echo "Run scripts/bootstrap-worker.sh first." >&2; exit 1; }
version=$(sed -nE 's/^project\(StemForge VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' CMakeLists.txt)
[ -n "$version" ] || { echo "No version in CMakeLists.txt." >&2; exit 1; }

scripts/build.sh
scripts/package-worker.sh
.venv/bin/python installer/collect-licenses.py

built=build-ninja/StemForge_artefacts/Release
stage=installer/build/pkg
out=installer/build/out
rm -rf "$stage"
mkdir -p "$stage"/{app,vst3,support,resources} "$out"
ditto "$built/Standalone/StemForge.app" "$stage/app/StemForge.app"
ditto "$built/VST3/StemForge.vst3" "$stage/vst3/StemForge.vst3"
ditto worker/dist/stem_worker "$stage/support/worker"
ditto installer/build/licenses "$stage/support/licenses"
cp installer/LICENSING.txt "$stage/support/"
cp installer/LICENSING.txt "$stage/resources/"
sed "s/@VERSION@/$version/g" installer/macos/distribution.xml > "$stage/distribution.xml"

# Apple Silicon runs nothing unsigned. "-" signs without an Apple Developer ID.
for bundle in "$stage/app/StemForge.app" "$stage/vst3/StemForge.vst3"; do
    codesign --force --sign - "$bundle"
    codesign --verify --deep --strict "$bundle"
done

# make_package <part> <destination> [pkgbuild arguments]
make_package() {
    local part=$1 destination=$2
    shift 2
    local settings="$stage/$part.plist"
    pkgbuild --analyze --root "$stage/$part" "$settings"
    # Otherwise the installer replaces a copy it finds elsewhere, such as in a build folder.
    # pkgbuild leaves these keys out for some bundles, and PlistBuddy sets only keys that exist.
    if /usr/libexec/PlistBuddy -c "Print :0" "$settings" >/dev/null 2>&1; then
        for key in BundleIsRelocatable BundleIsVersionChecked; do
            /usr/libexec/PlistBuddy -c "Delete :0:$key" "$settings" >/dev/null 2>&1 || true
            /usr/libexec/PlistBuddy -c "Add :0:$key bool false" "$settings"
        done
    fi
    pkgbuild --root "$stage/$part" --component-plist "$settings" --install-location "$destination" \
        --identifier "com.pluginsbydom.stemforge.$part" --version "$version" "$@" "$stage/$part.pkg"
}
make_package app /Applications
make_package vst3 /Library/Audio/Plug-Ins/VST3
# The plugin looks for its worker here.
make_package support "/Library/Application Support/Plugins by Dom/StemForge" --scripts installer/macos/scripts

productbuild --distribution "$stage/distribution.xml" --package-path "$stage" --resources "$stage/resources" "$out/StemForge-macOS.pkg"
shasum -a 256 "$out/StemForge-macOS.pkg"
