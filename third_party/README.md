# Third-party speech engines

Both are copied from the Android app (lloydstellar/robot-vocal-android,
`app/src/main/cpp`), which took them from their upstream releases. Their
licences are in `licenses/` and in each folder.

- `flite/`: Flite 2.2 with the kal diphone voice, the US English front end and
  CMUdict. Unchanged. The POSIX file mapping is left out of the Windows build;
  `core/voice/native/flite_mmap_none.c` stands in for it.
- `espeak-ng/`: eSpeak NG 1.52.0, the library and ucd-tools. Its English data
  lives in `resources/espeak-ng-data`.
- `espeak-ng-msvc/`: small stand-ins for the POSIX headers eSpeak NG includes,
  for MSVC only. Written for Robot Vocal.
- `espeak-ng-mac/`: an `endian.h` for macOS, which has none, mapping the
  byte-order macros eSpeak NG uses to `OSByteOrder.h`. Written for Robot Vocal.

## Changes to eSpeak NG

Each change is marked with a `Robot Vocal` comment.

- `include/espeak-ng/speak_lib.h`, `espeak_ng.h`: with `LIBESPEAK_NG_STATIC`
  the API is declared plain instead of imported from a DLL, since the plugin
  links the library statically.
- `libespeak-ng/config.h`: the app's build configuration (synchronous
  synthesis, the Klatt voices), with no `mkstemp` on Windows.
- `libespeak-ng/wavegen.c`, `klatt.c`, `klatt.h`: state that was kept in
  `static` variables inside functions (the pitch flutter, the gain control,
  the Klatt glottal source and noise filter) moved to file scope, and
  `WavegenSetVoice()` clears it. Every word is a separate call with its voice
  set again, so a word now renders the same whatever eSpeak spoke before it.
  The plugin renders lines in parallel, which hands words to eSpeak in any
  order; without this a take came out slightly different on every render.
