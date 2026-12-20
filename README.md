# robot-vocal-vst
Robot vocals from typed lyrics, every syllable on the beat. VST3 project. Port from my Android App.

The sound engine is the app's, ported to C++: the same flows, voices and
effects. The plugin plays it on the timeline of the DAW. It is built and tested
for Ableton Live 12 on Windows and macOS, and runs in other VST3 hosts and, on
Linux, as a VST3 and an LV2.

## How it plays

Type the lyrics on the WORDS page: one rap line per line, a blank line between
blocks. Every line is a key. C1 plays the first line, C#1 the second, and so
on (the OUT page sets the first key).

A line starts on the first bar line after its note starts. Start the note a
beat early and a line with a pickup ("I | am the voice of the machine") gets
its pickup before the bar line. Start it on the bar line and the line plays
without the pickup. Let go early and the line finishes the syllable it is in.
Hold a note past its line and the next line of the block follows.

DRAG MIDI CLIP drops a Live clip with one note per line into the arrangement
or a clip slot. It starts with a bar of silence in which the first line's
pickup comes in, then loops the song from the first line's bar line, with that
pickup again in the loop's last beat, so it runs on without a gap. In any
other host it drops a MIDI file with the same notes, which the host has to
loop from its second bar itself. DRAG AUDIO on the OUT page drops the loop as
a WAV. DRAG KEY NAMES is a rack for Live and is off in other hosts.

The plugin reports 150 ms of latency to the host, so the consonants before a
beat can sound before it.

On the STEPS page you change a single syllable: click it on the step row, then
move it, give it its own note or a stutter, or set the line to 1 to 4 bars or
its own flow.

## Voices and effects

58 voices in seven banks: formant voices, 8-bit home computer voices, the Klatt
voices of whackintalk, Flite's kal, the TMS5100 speech chip of a 1978 talking
spelling toy, eSpeak NG with its robosoft and klatt variants, and HUMANOID.
SPELLER II feeds the chip from Kitten TTS, a small neural voice run by ONNX
Runtime; the eight HUMANOID voices are Kitten's own speakers, put on the beat
and on the song's note. After the voice come a robot effect (vocoders,
talkboxes, speech chips), movement and room, all in time with the song.

17 flows place the syllables, from robot 8ths and boom bap to six electro
flows for 128 to 142 BPM after Kraftwerk, Planet Rock, Aux 88 and Anthony
Rother (see `docs/research/electro-flows.md`).

## Manual

`docs/manual/RobotVocal-Manual.pdf` explains installing and using the plugin.
Its screenshots and tables come from the plugin itself: build the `Tests`
target, run `Tests "[.manual]"`, then `python docs/manual/build.py`, which
prints the PDF with Edge or Chrome.

## Update check

When its panel opens, Robot Vocal asks <https://lloydstellar.nl/updates.json>
whether there is a newer version, at most once a day for all Lloyd Stellar
plug-ins together, and if so shows "NEW VERSION 0.x.y AVAILABLE" next to
ROBOT VOCAL at the top. The code is [lloydstellar/update-check](https://github.com/lloydstellar/update-check)
(MIT), which CMake fetches at a fixed tag; its README says exactly what is
sent and kept. Users turn it off by clicking ROBOT VOCAL at the top left.
`LLOYDSTELLAR_NO_UPDATE_CHECK=1` turns it off too: the workflows set it, so
tests and pluginval don't ask the website.

## Building

Windows 10 or 11 with Visual Studio 2022 (C++ workload), CMake 3.25 or newer
and git. The first `cmake -S` needs the internet: it fetches the update check.

```
git clone --recurse-submodules https://github.com/lloydstellar/robot-vocal-vst.git
cd robot-vocal-vst
cmake -S . -B Builds -G "Visual Studio 17 2022"
cmake --build Builds --config Release --target RobotVocal_VST3
```

The plugin lands in `Builds/RobotVocal_artefacts/Release/VST3`.
`tools/install.ps1` copies it to the system VST3 folder (with Live closed).
`tools/package-windows.ps1` packs it into `dist/RobotVocal-<version>-Windows.zip`
for the download page, with INSTALL.txt and the manual, and checks that the zip
holds the whole bundle with the eSpeak NG data.

Tests: build the `Tests` target and run `Builds/Release/Tests.exe`. The plugin
also passes [pluginval](https://github.com/Tracktion/pluginval) at strictness
10 and the validator of the Steinberg VST3 SDK (run them with
`LLOYDSTELLAR_NO_UPDATE_CHECK=1`).

### macOS

The macOS build is a VST3 and an Audio Unit for Apple Silicon and Intel, for
macOS 11 and later. The `macOS` workflow on GitHub Actions builds it, runs the
tests, packs `Install Robot Vocal.pkg` with INSTALL.txt and the manual in a
zip (`tools/package-macos.sh`), installs that package on the runner and runs
pluginval and auval on the installed plug-ins (Actions > macOS > Run workflow).
To build on a Mac yourself, with Xcode's command line tools, CMake and Ninja:

```
cmake -B Builds -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build Builds --target RobotVocal_VST3 RobotVocal_AU
```

The installer (`packaging/macos`) puts the VST3 and the Audio Unit in
`/Library/Audio/Plug-Ins` and removes a copy that the install script of 0.1
put in the user's own Library folder. The bundles are signed ad hoc; the installer
is not signed with a Developer ID or notarized, so users open it once through
System Settings > Privacy & Security (INSTALL.txt). Files that Installer writes
carry no quarantine flag, so the plug-in then loads without further steps.

### Linux

The Linux build is a VST3 and an LV2 for x86_64. The `Linux` workflow on
GitHub Actions builds it on Ubuntu 22.04, runs the tests and pluginval, and
uploads a tar.gz with `install.sh` and INSTALL.txt (Actions > Linux > Run
workflow). It links the C++ runtime in, so it only needs glibc 2.35 or later
(Ubuntu 22.04, Debian 12, Fedora 36 and newer) plus ALSA, FreeType,
Fontconfig and X11. It loads libcurl only when the update check runs, so it
works without it; the check then finds nothing. A build made on a newer distribution, such as Arch, only
loads on systems at least as new: fine for testing, not for the download.
To build yourself, with GCC 12 or newer, CMake, and JUCE's libraries
(on Ubuntu: `libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev
libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev
libcurl4-openssl-dev`):

```
cmake -B Builds -DCMAKE_BUILD_TYPE=Release
cmake --build Builds --target RobotVocal_VST3 RobotVocal_LV2
```

`rv-render` renders lyrics to a WAV without a DAW:
`rv-render --text "I am the voice of the machine" --voice espeak/klatt --out take.wav`.
Run it without arguments for the flows and voices.

## Licence

GPL-3.0, see LICENSE. eSpeak NG is GPL-3.0 as well. JUCE 9 is used under the
AGPL-3.0; Flite, CMUdict, MAME's TMS5110 tables, whackintalk, Kitten TTS
(Apache-2.0), ONNX Runtime and the update check (MIT) and the Barlow and DSEG
fonts have their own licences. All of these are
in `licenses/`, which every download carries next to LICENSE.txt.
`third_party/README.md` lists what was changed in the speech engines.
