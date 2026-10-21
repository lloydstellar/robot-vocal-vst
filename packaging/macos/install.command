#!/bin/bash
# Installs Robot Vocal for this user: the VST3 and the Audio Unit.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
vst3="$HOME/Library/Audio/Plug-Ins/VST3"
components="$HOME/Library/Audio/Plug-Ins/Components"

mkdir -p "$vst3" "$components"
rm -rf "$vst3/Robot Vocal.vst3" "$components/Robot Vocal.component"
cp -R "$here/Robot Vocal.vst3" "$vst3/"
cp -R "$here/Robot Vocal.component" "$components/"

# A downloaded file carries a quarantine flag, and macOS does not load an unsigned plug-in that has one
xattr -dr com.apple.quarantine "$vst3/Robot Vocal.vst3" "$components/Robot Vocal.component" 2>/dev/null || true

# Hosts see a new Audio Unit once the system has looked again
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo "Robot Vocal is installed in:"
echo "  $vst3"
echo "  $components"
echo "Start Ableton Live; it finds new plug-ins when it starts."
