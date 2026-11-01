# Robot Vocal VST3

A VST3 instrument (JUCE 9, C++20) that raps typed lyrics, ported from the
Android app lloydstellar/robot-vocal-android. Lines of the lyrics are played by
MIDI notes ("lines as notes"), on the host's timeline.

## Layout

- `core/`: the sound engine without JUCE (text, flow, timing, voices, effects,
  the line renderer and the line player). Ported from the app's Kotlin; keep
  behaviour and names close to the app so its tests carry over.
- `source/`: the plugin (processor, state, background render, MIDI and audio
  export, the front panel and its pages).
- `tests/`: Catch2. `tests/core` holds the app's ported tests, `tests/plugin`
  the plugin's.
- `third_party/`: Flite and eSpeak NG as C sources; changes are listed in
  `third_party/README.md` and marked `Robot Vocal` in the code.

## Rules

- Code, comments, identifiers, logs, test names and commits in English.
- Match the surrounding style: JUCE-like spacing (`f (x)`), doc comments that
  say what a thing is for, no dead code.
- The UI follows the app's front panel: one amber main action, lamps only for
  real states, teal and red only behind display glass, a help line at the
  bottom fed by tooltips.
- Before installing a build: all tests, pluginval at strictness 10 and the
  Steinberg validator pass.

## Commands

```
cmake -S . -B Builds -G "Visual Studio 17 2022"     # again after adding files
cmake --build Builds --config Release --target Tests
Builds\Release\Tests.exe --reporter compact          # filter with tags: [play] [steps] ...
cmake --build Builds --config Release --target RobotVocal_VST3
powershell -ExecutionPolicy Bypass -File tools\install.ps1
powershell -ExecutionPolicy Bypass -File tools\package-windows.ps1   # the zip for the download page, in dist
```
