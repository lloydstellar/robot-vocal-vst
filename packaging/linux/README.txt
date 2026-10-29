Robot Vocal for Linux (64-bit Intel and AMD)

What you need
- A 64-bit Linux on an Intel or AMD processor (x86_64), from 2022 or later:
  Ubuntu 22.04, Linux Mint 21, Debian 12, Fedora 36 or newer, or a rolling
  distribution such as Arch. ARM computers, such as a Raspberry Pi, cannot
  run it.
- A DAW that loads VST3 plug-ins (Bitwig Studio, Reaper, Ardour, Renoise,
  Tracktion Waveform) or LV2 plug-ins (Ardour, Carla, Qtractor).
- ALSA, FreeType, Fontconfig and the X11 libraries. Every Linux desktop has
  them. On Wayland the plug-in window opens through XWayland, which most
  desktops start on their own.

Install it like this:

1. Close your DAW.
2. Unpack the download. You get a folder with Robot Vocal.vst3,
   Robot Vocal.lv2, install.sh and this file.
3. Open a terminal in that folder and run:  bash install.sh
4. Start your DAW. If Robot Vocal does not show up, let the DAW scan for new
   plug-ins (Bitwig and Reaper look in ~/.vst3, Ardour and Carla also in
   ~/.lv2).

You can also copy the plug-ins yourself:
  Robot Vocal.vst3  to  ~/.vst3
  Robot Vocal.lv2   to  ~/.lv2
Both are folders. Copy them whole: the ESPEAK NG voices read their data from
inside them. Use one of the two in your DAW, not both.

Ableton Live does not run on Linux. In any other DAW, DRAG MIDI CLIP gives a
MIDI file: a bar of silence with the first pickup, then the song. To loop the
song, loop the clip from its second bar. DRAG KEY NAMES only works in Live.

RobotVocal-Manual.pdf explains every page of the plug-in.

To check that it works:

1. Put Robot Vocal on an instrument track. The panel opens with four lines
   of lyrics.
2. Press PREVIEW while the DAW stands still: the lyrics rap over an example
   beat.
3. Drag the amber DRAG MIDI CLIP key onto the track at bar 1 and play: every
   line comes on its bar.
4. On the VOICE page, choose the ESPEAK NG bank and a voice: it has to sound,
   since those voices read their data from inside the plug-in.

To remove it, delete Robot Vocal.vst3 from ~/.vst3 and Robot Vocal.lv2 from
~/.lv2.
