#!/bin/sh
# Checks the zip from tools/package-macos.sh: it holds the installer, INSTALL.txt, the
# manual and the licences; the installer runs natively on both architectures and holds a
# universal, validly signed VST3 and Audio Unit, with the eSpeak NG data, for the system
# plug-in folders. With passwordless sudo (a CI runner) it also installs the package and
# checks the installed bundles; the workflow then runs pluginval and auval on them.
#
#   tools/check-macos-pkg.sh dist/RobotVocal-VERSION-macOS.zip
set -eu
ZIP=$1
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
ditto -x -k "$ZIP" "$TMP/zip"
ls -l "$TMP/zip"/*/
TOP=$(find "$TMP/zip" -mindepth 1 -maxdepth 1 -type d | head -1)
for f in "Install Robot Vocal.pkg" INSTALL.txt RobotVocal-Manual.pdf LICENSE.txt licenses; do
    [ -e "$TOP/$f" ] || { echo "$f is missing from $ZIP" >&2; exit 1; }
done
PKG="$TOP/Install Robot Vocal.pkg"

pkgutil --expand-full "$PKG" "$TMP/x"
grep -q 'hostArchitectures="arm64,x86_64"' "$TMP/x/Distribution" || { echo "the installer is not native on both architectures" >&2; exit 1; }

# check ID FOLDER BUNDLE: the package ID holds BUNDLE for /Library/Audio/Plug-Ins/FOLDER
check ()
{
    bundle="$TMP/x/RobotVocal-$1.pkg/Payload/Library/Audio/Plug-Ins/$2/$3"
    [ -d "$bundle" ] || { echo "RobotVocal-$1.pkg has no Library/Audio/Plug-Ins/$2/$3" >&2; exit 1; }
    lipo -archs "$bundle/Contents/MacOS/Robot Vocal" | grep -q "x86_64 arm64" || { echo "$3 is not universal" >&2; exit 1; }
    test -f "$bundle/Contents/Resources/espeak-ng-data/phondata"
    for file in model.int8.onnx voices.bin tokens.txt; do
        test -f "$bundle/Contents/Resources/kitten/$file"
    done
    lipo -archs "$bundle/Contents/Resources/kitten/librv-onnxruntime.dylib" | grep -q "x86_64 arm64" || { echo "the runtime of SPELLER II in $3 is not universal" >&2; exit 1; }
    codesign --verify --deep --strict "$bundle"
    if grep -q "<relocate>" "$TMP/x/RobotVocal-$1.pkg/PackageInfo"; then
        echo "$3 is relocatable" >&2; exit 1
    fi
}
check vst3 VST3 "Robot Vocal.vst3"
check au Components "Robot Vocal.component"

if sudo -n true 2> /dev/null; then
    sudo installer -pkg "$PKG" -target /
    for installed in "/Library/Audio/Plug-Ins/VST3/Robot Vocal.vst3" "/Library/Audio/Plug-Ins/Components/Robot Vocal.component"; do
        [ -d "$installed" ] || { echo "not installed at $installed" >&2; exit 1; }
        codesign --verify --deep --strict "$installed"
        if xattr -r "$installed" | grep -q com.apple.quarantine; then
            echo "$installed carries a quarantine flag" >&2; exit 1
        fi
        echo "installed: $installed"
    done
else
    echo "no passwordless sudo: the install test is skipped"
fi
echo "package OK"
