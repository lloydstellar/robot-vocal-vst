#!/bin/sh
# Packs a Release build of Robot Vocal for the download page:
# dist/RobotVocal-VERSION-macOS.zip with "Install Robot Vocal.pkg", INSTALL.txt, the manual and the licences.
#
#   tools/package-macos.sh [ARTEFACTS_DIR]
#
# ARTEFACTS_DIR defaults to Builds/RobotVocal_artefacts/Release. The installer puts the VST3 in
# /Library/Audio/Plug-Ins/VST3 and the Audio Unit in /Library/Audio/Plug-Ins/Components. Both
# bundles are signed ad hoc; the installer is not signed and not notarized, so users open it
# once through System Settings > Privacy & Security (INSTALL.txt). Files that Installer writes
# carry no quarantine flag, so the plug-in then loads without a Terminal command.
# macOS only: it needs pkgbuild and productbuild.
set -eu
cd "$(dirname "$0")/.."

ARTEFACTS=${1:-Builds/RobotVocal_artefacts/Release}
VERSION=$(cat VERSION)
TOP="Robot Vocal $VERSION macOS"
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
mkdir -p "$STAGE/$TOP" "$STAGE/packages" "$STAGE/resources"

# component ID FOLDER BUNDLE: one package that puts BUNDLE in /Library/Audio/Plug-Ins/FOLDER
component ()
{
    root="$STAGE/root-$1"
    mkdir -p "$root/Library/Audio/Plug-Ins/$2"
    ditto "$ARTEFACTS/$3" "$root/Library/Audio/Plug-Ins/$2/$(basename "$3")"
    bundle="$root/Library/Audio/Plug-Ins/$2/$(basename "$3")"
    test -f "$bundle/Contents/Resources/espeak-ng-data/phondata"
    test -f "$bundle/Contents/Resources/kitten/librv-onnxruntime.dylib"
    xattr -cr "$bundle"
    codesign --force --deep --sign - "$bundle"
    codesign --verify --deep --strict "$bundle"
    # not relocatable, so Installer never puts the new version next to another copy it finds
    pkgbuild --analyze --root "$root" "$STAGE/$1.plist"
    n=0
    while /usr/libexec/PlistBuddy -c "Print :$n" "$STAGE/$1.plist" > /dev/null 2>&1; do
        /usr/libexec/PlistBuddy -c "Delete :$n:BundleIsRelocatable" "$STAGE/$1.plist" 2> /dev/null || true
        /usr/libexec/PlistBuddy -c "Add :$n:BundleIsRelocatable bool false" "$STAGE/$1.plist"
        n=$((n + 1))
    done
    pkgbuild --root "$root" --component-plist "$STAGE/$1.plist" \
        --identifier "com.lloydstellar.robotvocal.$1" --version "$VERSION" --install-location / \
        --scripts "packaging/macos/scripts/$1" "$STAGE/packages/RobotVocal-$1.pkg"
}
component vst3 VST3 "VST3/Robot Vocal.vst3"
component au Components "AU/Robot Vocal.component"

for f in packaging/macos/resources/*; do
    sed "s/@VERSION@/$VERSION/g" "$f" > "$STAGE/resources/$(basename "$f")"
done
sed "s/@VERSION@/$VERSION/g" packaging/macos/distribution.xml > "$STAGE/distribution.xml"
productbuild --distribution "$STAGE/distribution.xml" --resources "$STAGE/resources" \
    --package-path "$STAGE/packages" "$STAGE/$TOP/Install Robot Vocal.pkg"

cp packaging/macos/INSTALL.txt docs/manual/RobotVocal-Manual.pdf "$STAGE/$TOP/"
cp LICENSE "$STAGE/$TOP/LICENSE.txt"
cp -R licenses "$STAGE/$TOP/"
mkdir -p dist
OUT="dist/RobotVocal-$VERSION-macOS.zip"
rm -f "$OUT"
(cd "$STAGE" && ditto -c -k --sequesterRsrc --keepParent "$TOP" "$OLDPWD/$OUT")
echo "$OUT"
