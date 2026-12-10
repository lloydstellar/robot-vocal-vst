Robot Vocal for Windows (64-bit, Windows 10 or 11)

Install it like this:

1. Close Ableton Live.
2. Unzip the download. You get a folder with Robot Vocal.vst3,
   RobotVocal-Manual.pdf and this file.
3. Copy the folder Robot Vocal.vst3 to C:\Program Files\Common Files\VST3.
   Windows asks for permission to copy to this folder: click Continue.
4. Start Live. In Settings > Plug-Ins, turn on "Use VST3 Plug-In System
   Folders" if it is off, and press Rescan if Robot Vocal does not show up
   under Plug-Ins.

Robot Vocal.vst3 is a folder, not a single file. Copy it whole: the ESPEAK NG
voices read their data from inside it.

The first download of version 0.1.0 held only the file Robot Vocal.vst3,
without that data, so its ESPEAK NG voices made no sound. If you installed
it, delete the file Robot Vocal.vst3 from C:\Program Files\Common Files\VST3
first, then copy the folder as in step 3.

Robot Vocal asks lloydstellar.nl at most once a day whether there is a newer
version. If there is, the address at the bottom right of its panel says
"Update" with the new version number: click it to open the download page.
The request carries no ID and nothing about your music, and Robot Vocal
never downloads anything by itself. To turn the check off, click ROBOT VOCAL at the
top left of the panel and untick CHECK FOR UPDATES. The manual has the details.

RobotVocal-Manual.pdf explains every page of the plug-in.

To check that it works in Live 12:

1. Put Robot Vocal on a MIDI track. The panel opens with four lines of lyrics.
2. Press PREVIEW while Live stands still: the lyrics rap over an example beat.
3. Drag the amber DRAG MIDI CLIP key into the arrangement and play: every line
   comes on its bar line.
4. On the VOICE page, choose the ESPEAK NG bank and a voice: it has to sound,
   and every voice in the bank sounds different.
5. Drag DRAG AUDIO (OUT page) onto an audio track: a WAV of the song.

To remove it, delete the folder Robot Vocal.vst3 from
C:\Program Files\Common Files\VST3.
