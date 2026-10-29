#!/bin/bash
# Installs Robot Vocal for this user: the VST3 and the LV2.
set -e

here="$(cd "$(dirname "$0")" && pwd)"
vst3="$HOME/.vst3"
lv2="$HOME/.lv2"

mkdir -p "$vst3" "$lv2"
rm -rf "$vst3/Robot Vocal.vst3" "$lv2/Robot Vocal.lv2"
cp -R "$here/Robot Vocal.vst3" "$vst3/"
cp -R "$here/Robot Vocal.lv2" "$lv2/"

echo "Robot Vocal is installed in:"
echo "  $vst3"
echo "  $lv2"
echo "Start your DAW, or let it scan for new plug-ins."
