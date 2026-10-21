# Windows shims for eSpeak NG

eSpeak NG includes a few POSIX headers. MSVC has none of them, so this folder
holds the small parts of them the library uses. It is on the include path of
the eSpeak NG target on Windows only (see core/CMakeLists.txt). Written for
Robot Vocal, under the same license as the plugin (GPL-3.0-or-later).

The changes to eSpeak NG itself are listed in `third_party/README.md`.
