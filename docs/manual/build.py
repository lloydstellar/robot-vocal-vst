"""Builds the user manual: manual.html from the text below, the screenshots in
img/ and the tables in data.json (both made by Tests.exe "[.manual]"), then
RobotVocal-Manual.pdf with Microsoft Edge (or Chrome) in headless mode.

    python docs/manual/build.py
"""
import html
import json
import os
import pathlib
import shutil
import subprocess

HERE = pathlib.Path(__file__).resolve().parent
DATA = json.loads((HERE / "data.json").read_text(encoding="utf-8"))
VERSION = DATA["version"]

FLOW_SOUNDS = {
    "ROBOT 8THS": "One syllable on every 8th note, flat and even.",
    "WORD PER BEAT": "Every word starts on a beat. Good for lists and commands.",
    "CALL AND RESPONSE": "A line in one bar, its answer in the next.",
    "ELECTRO 3+3+2": "Syllables in groups of 3, 3 and 2 16th notes: the electro bounce.",
    "COUNTDOWN": "One word per beat, for counts and lists.",
    "MANTRA": "A short hook every half bar, each with a pickup.",
    "BACKBEAT POP": "Words around beats 2 and 4, so the kick has beats 1 and 3.",
    "DOTTED DRIVE": "Syllables a dotted 8th apart (3+3+3+3+2+2).",
    "SHUFFLE BOT": "Swung 8ths on a triplet grid.",
    "COMMAND": "Short commands on beats 1 and 2, then a long rest.",
    "OLD-SCHOOL COUPLET": "Early rap: even lines with the rhyme on beat 4.",
    "BOOM BAP LAID BACK": "Dense, with swing, a little behind the beat.",
    "PICKUP FLOW": "Lines that start on the last 16ths of the bar before.",
    "16TH RAPID FIRE": "A syllable on almost every 16th note.",
    "TRIPLET FLOW": "Three syllables per beat.",
    "HALF-TIME TRAP": "A half-time feel over two bars.",
    "STUTTER SNAP": "Short snaps on each beat.",
}

GROUP_ORDER = ["UNDER 100 BPM", "100-120 BPM", "120-145 BPM", "145+ BPM"]

"""The numbered callouts on the panel: the part, where on it the number sits (as
a share of its width and height, so it lands on an edge clear of its text), its
name and what it does."""
CALLOUTS = [
    ("line", (0.75, 0.0), "Line display", "The line that plays, or the line you edit, with its key and its pickup."),
    ("tempo", (0.08, 0.0), "BPM, BAR and STEP", "Live's tempo, and the bar and step of the line that plays."),
    ("drag", (0.0, 0.5), "DRAG MIDI CLIP", "Drag the song into Live as a clip with one note per line."),
    ("preview", (0.5, -0.2), "PREVIEW", "Hear the song on an example beat, without a clip."),
    ("flow", (0.5, -0.07), "FLOW", "How the syllables are placed in the bar."),
    ("voice", (0.5, -0.07), "VOICE", "The voice that raps."),
    ("steps", (0.0, 0.55), "Step row", "The syllables of one bar of the line, with the pickup in front."),
    ("follow", (0.84, -0.75), "FOLLOW", "The step row follows what plays, or stays on the line you edit."),
    ("pages", (0.0, 0.6), "Page keys", "WORDS, STEPS, VOICE, EFFECT and OUT open the pages below them."),
    ("help", (0.0, 0.5), "Help line", "Point at a control and this line says what it does."),
    ("site", (-0.3, 0.5), "lloydstellar.nl", "The maker's website. Click it to open it in your browser."),
]

"""Flows whose echoes in the code are notes on the style more than names to think of."""
THINK_OF = {
    "BOOM BAP LAID BACK": "90s boom bap",
    "HALF-TIME TRAP": "Trap, UK drill",
    "STUTTER SNAP": "The Scotch snap: short, then long",
}


def esc(text):
    return html.escape(str(text))


def panel_box(key):
    panel = DATA["panel"]
    if key == "help":
        site = panel["site"]
        return {"x": panel["line"]["x"], "y": site["y"], "w": 0, "h": site["h"]}
    return panel[key]


def shot(name, caption, callouts=None):
    marks = ""
    if callouts:
        panel = DATA["panel"]
        for number, (key, (u, v), _, _) in enumerate(callouts, start=1):
            box = panel_box(key)
            x = (box["x"] + u * box["w"]) / panel["width"] * 100
            y = (box["y"] + v * box["h"]) / panel["height"] * 100
            marks += f'<span class="mark" style="left:{x:.2f}%;top:{y:.2f}%">{number}</span>'
    return f'<figure><div class="shot"><img src="img/{name}.png" alt="">{marks}</div><figcaption>{caption}</figcaption></figure>'


def table(headers, rows, cls=""):
    head = "".join(f"<th>{esc(h)}</th>" for h in headers)
    body = "".join("<tr>" + "".join(f"<td>{esc(c)}</td>" for c in row) + "</tr>" for row in rows)
    return f'<table class="{cls}"><thead><tr>{head}</tr></thead><tbody>{body}</tbody></table>'


def flows_table():
    flows = sorted(DATA["flows"], key=lambda f: (GROUP_ORDER.index(f["group"]), f["middle"]))
    rows = [(f["name"], f["bpm"], f["syllables"], FLOW_SOUNDS.get(f["name"], ""), THINK_OF.get(f["name"], f["echoes"])) for f in flows]
    parts = []
    for group in GROUP_ORDER:
        members = [r for r, f in zip(rows, flows) if f["group"] == group]
        if members:
            parts.append(f"<h3>{esc(group)}</h3>" + table(["Flow", "BPM", "Syllables", "How it goes", "Think of"], members, "flows"))
    return "".join(parts)


def voices_table():
    rows = [(v["bank"], v["name"], v["description"]) for v in DATA["voices"]]
    return table(["Bank", "Voice", "Description"], rows, "voices")


def effects_table(key, title):
    rows = [(p["name"], p["description"]) for p in DATA[key]]
    return table([title, "Description"], rows, "effects")


def callout_list():
    items = "".join(f"<li><b>{esc(title)}</b>: {esc(text)}</li>" for _, _, title, text in CALLOUTS)
    return f'<ol class="callouts">{items}</ol>'


BODY = f"""
<section class="cover">
  <div class="brand">ROBOT VOCAL</div>
  <h1>User manual</h1>
  <p class="lead">Robot vocals from typed lyrics, every syllable on the beat.</p>
  <img class="cover-shot" src="img/panel.png" alt="">
  <p class="meta">Version {esc(VERSION)} &middot; Made for Ableton Live 12 &middot; Windows, macOS and Linux &middot; lloydstellar.nl</p>
</section>

<section>
<h2>1. What Robot Vocal does</h2>
<p>Robot Vocal is an instrument plug-in. You type lyrics, and it raps them with a robot voice, every syllable on the beat of your song.</p>
<p>Each line of the lyrics has its own key. A MIDI note on that key plays the line at the tempo of your Live set. Robot Vocal can make the MIDI clip for you: one note for every line, ready to drag into Live.</p>
<p>It comes with {len(DATA["voices"])} voices, {len(DATA["flows"])} flows (ways to place the syllables in the bar) and effects such as vocoders, talkboxes and delays.</p>
</section>

<section>
<h2>2. Installation</h2>
<p>Robot Vocal is a VST3 plug-in on Windows, a VST3 and an Audio Unit on macOS, and a VST3 and an LV2 on Linux. Installing it means putting the plug-in in the folder where your DAW looks for plug-ins.</p>

<h3>Windows</h3>
<ol class="steps">
  <li>Close Ableton Live.</li>
  <li>Unzip the download.</li>
  <li>Copy the folder <code>Robot Vocal.vst3</code> to <code>C:\\Program Files\\Common Files\\VST3</code>. Windows asks for permission to copy to this folder: click <b>Continue</b>.</li>
  <li>Start Live. Open <b>Settings</b> (Ctrl+,), go to <b>Plug-Ins</b> and turn on <b>Use VST3 Plug-In System Folders</b>.</li>
  <li>If Robot Vocal does not show up under <b>Plug-Ins</b> in Live's browser, click <b>Rescan</b> in the same settings.</li>
</ol>
<p class="note"><code>Robot Vocal.vst3</code> is a folder, not a single file. Copy the whole folder: the ESPEAK NG voices read their data from inside it.</p>

<h3>macOS</h3>
<p>The download works on Apple Silicon and Intel Macs with macOS 11 or later. Robot Vocal is not yet signed by a registered Apple developer, so macOS blocks it until the install script has run. The script takes care of that.</p>
<ol class="steps">
  <li>Close Ableton Live.</li>
  <li>Unzip the download. You get a folder with <code>Robot Vocal.vst3</code>, <code>Robot Vocal.component</code>, <code>install.command</code> and <code>README.txt</code>.</li>
  <li>Open <b>Terminal</b> (Applications &gt; Utilities &gt; Terminal).</li>
  <li>Type <code>bash</code> and a space, drag <code>install.command</code> from the folder into the Terminal window, and press Return.</li>
  <li>Start Live. Open <b>Settings</b> (Cmd+,), go to <b>Plug-Ins</b> and turn on <b>Use VST3 Plug-In System Folders</b> and, for the Audio Unit, <b>Use Audio Units</b>. Click <b>Rescan</b> if Robot Vocal does not show up.</li>
</ol>
<div class="keep"><p>The script copies the plug-ins to these folders in your home folder. You can also copy them there yourself:</p>
{table(["Plug-in", "Folder"], cls="keep", rows=[("Robot Vocal.vst3", "~/Library/Audio/Plug-Ins/VST3"), ("Robot Vocal.component", "~/Library/Audio/Plug-Ins/Components")])}</div>
<p class="note">To open the Library folder in Finder, choose <b>Go &gt; Go to Folder</b> (Cmd+Shift+G) and type <code>~/Library/Audio/Plug-Ins</code>. If you copy the plug-ins yourself, run this in Terminal afterwards, or macOS will not load them:<br><code>xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Robot Vocal.vst3" ~/Library/Audio/Plug-Ins/Components/"Robot Vocal.component"</code></p>

<h3>Linux</h3>
<p>The download works on 64-bit Linux on an Intel or AMD processor, from 2022 or later: Ubuntu 22.04, Linux Mint 21, Debian 12, Fedora 36 or newer, or a rolling distribution such as Arch. ARM computers, such as a Raspberry Pi, cannot run it.</p>
<p>Live does not run on Linux. Robot Vocal works in DAWs that load VST3 plug-ins, such as Bitwig Studio, Reaper, Ardour, Renoise and Tracktion Waveform, or LV2 plug-ins, such as Ardour, Carla and Qtractor. Chapter 6 says what DRAG MIDI CLIP gives you there.</p>
<ol class="steps">
  <li>Close your DAW.</li>
  <li>Unpack the download. You get a folder with <code>Robot Vocal.vst3</code>, <code>Robot Vocal.lv2</code>, <code>install.sh</code> and <code>README.txt</code>.</li>
  <li>Open a terminal in that folder and type <code>bash install.sh</code>.</li>
  <li>Start your DAW. If Robot Vocal does not show up, let the DAW scan for new plug-ins.</li>
</ol>
<div class="keep"><p>The script copies the plug-ins to these folders in your home folder. You can also copy them there yourself:</p>
{table(["Plug-in", "Folder"], cls="keep", rows=[("Robot Vocal.vst3", "~/.vst3"), ("Robot Vocal.lv2", "~/.lv2")])}</div>
<p class="note">Robot Vocal needs ALSA, FreeType, Fontconfig and the X11 libraries. Every Linux desktop has them. On Wayland, its window opens through XWayland, which most desktops start on their own. Both plug-ins are folders: copy them whole, as the ESPEAK NG voices read their data from inside them. In a DAW that loads both formats, such as Ardour, use one of the two.</p>
</section>

<section>
<h2>3. Quick start</h2>
<ol class="steps">
  <li>Make a MIDI track in Live and drag Robot Vocal onto it from <b>Plug-Ins</b> in the browser. The panel opens with four lines of example lyrics.</li>
  <li>Type your own lyrics on the <b>WORDS</b> page: one rap line per line.</li>
  <li>Choose a <b>FLOW</b> and a <b>VOICE</b> with the arrows next to their displays.</li>
  <li>Press <b>PREVIEW</b> while Live stands still. You hear your lyrics on an example beat at the tempo of your set.</li>
  <li>Drag the amber <b>DRAG MIDI CLIP</b> key into the arrangement, onto the Robot Vocal track.</li>
  <li>Press play in Live.</li>
</ol>
</section>

<section>
<h2>4. How the lines play</h2>
<p>Every line of the lyrics is a key. The first line is C1, the second C#1, the third D1, and so on up the keyboard. You can move the first key on the OUT page.</p>
<ul>
  <li><b>A line starts on a bar line.</b> A note plays its line from the first bar line after the note starts.</li>
  <li><b>Start the note a beat early for the pickup.</b> Many lines start with a short word before the bar line, such as "I" in "I am the voice of the machine". This is the pickup. If the note starts a beat before the bar line, the pickup sounds there. If the note starts right on the bar line, the line plays without a pickup: the flow fits all its words in the bar.</li>
  <li><b>Let go to stop.</b> When the note stops, the line finishes the syllable it is in.</li>
  <li><b>Hold on to go on.</b> If you hold a note past the end of its line, the next line follows, up to a blank line in the lyrics.</li>
</ul>
<p>On the step row, the four keys under <b>PICKUP</b> are the last four 16th notes of the bar before the line. The keys in the color groups are the 16 steps of the bar.</p>
<p class="note">Robot Vocal reports a latency of 150 ms to Live. This lets the consonants before a beat sound before it. Live compensates for it automatically.</p>
</section>

<section>
<h2>5. The panel</h2>
{shot("panel", "The panel, with the WORDS page open.", CALLOUTS)}
{callout_list()}
<p>To make the window bigger or smaller, drag its bottom right corner, or choose a size on the OUT page. Your Live set keeps the size of each Robot Vocal in it, and a new Robot Vocal opens at the size you chose last. A window that does not fit your screen opens smaller.</p>
</section>

<section>
<h2>6. The MIDI clip and PREVIEW</h2>
{shot("actions", "DRAG MIDI CLIP and PREVIEW. The lamp under the drag key says the clip in Live no longer matches the lyrics.")}
<h3>DRAG MIDI CLIP</h3>
<p>Drag this key into the arrangement or into a clip slot. You get a clip with one note for every line. The clip starts with one bar of silence, in which the pickup of the first line comes in. After that, the clip loops the song from the bar line of the first line. The pickup of the first line is also in the last beat of the loop, so the loop runs on without a gap.</p>
<p>To make the song repeat in the arrangement, drag the right edge of the clip further to the right.</p>
<p>When you change the lyrics, the flow or the bars of a line, the lines may move. Then a lamp lights under the key with <b>LINES CHANGED: DRAG THE CLIP AGAIN</b>. Drag the clip again and delete the old one.</p>
<h3>In other DAWs</h3>
<p>Outside Live, such as in Bitwig Studio, Reaper or any DAW on Linux, DRAG MIDI CLIP gives you a MIDI file with the same notes. Drag it onto the Robot Vocal track. It starts with the bar of silence and the first pickup, then plays the song once. A MIDI file cannot say where a loop starts, so to repeat the song, loop the clip from its second bar. The lamp under the key works the same.</p>
<h3>PREVIEW</h3>
<p>Press <b>PREVIEW</b> to hear the song without dragging a clip. Robot Vocal plays the lines as the clip would, at Live's tempo, round and round, on an example beat that suits the flow. Change the flow or the voice and you hear the result as soon as it is ready.</p>
<p>PREVIEW only works while Live stands still. It stops when you press play in Live. The example beat is never part of an export.</p>
</section>

<section>
<h2>7. The WORDS page</h2>
{shot("page-words", "The WORDS page.")}
<ol class="steps">
  <li>Type your lyrics in the field on the left: one rap line per line.</li>
  <li>Leave a blank line between verses. A blank line ends a block: a held note does not go on past it.</li>
  <li>If a word is split into syllables the wrong way, type it in brackets with a hyphen between the syllables and the stressed syllable in capitals, for example <code>[ro-BOT]</code>.</li>
</ol>
<p>The <b>KEYS</b> list on the right shows the key of every line, and how it is placed: its pickup, its bars, <b>MOVED</b> when you moved syllables by hand, the name of its own flow if it has one, and <b>END</b> at the end of a block. Click a line to see it on the step row.</p>
</section>

<section>
<h2>8. The STEPS page</h2>
{shot("page-steps", "The STEPS page with the syllable \"voice\" chosen on the step row.")}
<p>On this page you change one syllable, or one line.</p>
<h3>A syllable</h3>
<ol class="steps">
  <li>Click a syllable on the step row. A ring shows it is chosen, and its name, step and note appear at the top of the page.</li>
  <li><b>EARLIER</b> and <b>LATER</b> move it one step. The other syllables of the line stay where they are. You can also click an empty step: the chosen syllable moves there, as long as it fits between the syllables before and after it.</li>
  <li><b>SHORTER</b> and <b>LONGER</b> set how many steps it sounds. The bar under the steps after a syllable shows how long it sounds. A syllable can sound up to the next syllable. For a longer note, move the next syllable later or give the line more bars.</li>
  <li><b>STUTTER</b> repeats the start of the syllable 2, 4 or 8 times: ro-ro-ro-robot.</li>
  <li>Click a key on the keyboard to give the syllable its own note. The dot marks the song's note. <b>BASE NOTE</b> puts the syllable back on it.</li>
</ol>
<p class="note">On its own, a flow lets a syllable sound 2 steps at most, and 3 at the end of a phrase. Only LONGER makes it longer.</p>
<h3>A line</h3>
<ul>
  <li><b>1 BAR</b> to <b>4 BARS</b> spread the line over that many bars. The lit key shows the bars the line has now.</li>
  <li><b>LINE FLOW</b> gives the line a flow of its own. <b>SONG FLOW</b> uses the flow on the panel.</li>
  <li><b>REFLOW</b> lets the flow place the line again. Its lamp is lit while syllables of the line are moved by hand.</li>
  <li><b>LINE</b> and <b>BAR OF THE LINE</b> choose which line, and which bar of it, the step row shows.</li>
</ul>
<p>The <b>FOLLOW</b> switch above the step row decides what the step row shows while Live plays. On, it follows the line and bar that play. Off, it stays on the line you are editing.</p>
</section>

<section>
<h2>9. The VOICE page</h2>
{shot("page-voice", "The VOICE page with the FORMANT bank.")}
<p>The voices come in six banks, one for each kind of voice machine. Click a bank, then click a voice. The line under the voices tells you what it sounds like.</p>
{shot("page-voice-espeak", "The ESPEAK NG bank.")}
<ul>
  <li><b>NOTE</b> is the note the voice raps on. <b>VOICE</b> uses the note the voice was made for.</li>
  <li><b>FEEL</b> moves each vowel a little after its step, as a share of the consonants before it. At 0 % the vowel is exactly on the step, where robot voices sound best.</li>
  <li><b>GATE</b> sets how long syllables sound within their steps. <b>FLOW</b> uses what the flow does.</li>
</ul>
<p>The VOICE display on the panel also chooses the voice: use the arrows, or click the display for a list by bank.</p>
</section>

<section>
<h2>10. The EFFECT page</h2>
{shot("page-effect", "The EFFECT page.")}
<ul>
  <li><b>ROBOT</b> is the effect on the voice itself: vocoders, talkboxes, a speech chip and more. The vocoders and talkboxes play on the note set on the VOICE page.</li>
  <li><b>MOTION</b> comes after the robot: ensembles, filter sweeps, beat repeats, panning.</li>
  <li><b>SPACE</b> is the room around the voice: delays on the beat and plate reverbs.</li>
</ul>
<p>The tables at the end of this manual describe every effect.</p>
</section>

<section>
<h2>11. The OUT page</h2>
{shot("page-out", "The OUT page.")}
<ul>
  <li><b>FIRST KEY</b> is the key that plays the first line. The keys above it play the lines after it.</li>
  <li><b>DRAG KEY NAMES</b> makes a MIDI Effect Rack for Live. Drag it onto the MIDI track, to the left of Robot Vocal. Live's piano roll then shows the words of each line on its key. Drag it again after you change the lyrics. Other DAWs cannot open the rack, so there the key is grey.</li>
  <li><b>DRAG AUDIO</b> gives you the song as a WAV file at the tempo of your set. It is the loop of the MIDI clip, starting on the bar line of the first line. Drag it onto an audio track.</li>
  <li><b>SIZE</b> sets the size of the window. New windows open at the size you chose last.</li>
</ul>
</section>

<section>
<h2>12. Choosing from a list</h2>
<p>Click a display, such as the FLOW display, to open its list. The flows come in four groups by tempo. Point at a group to see its flows, then click one. The lit lamp marks the current choice.</p>
<div class="pair">{shot("menu-flow", "The FLOW list, by tempo.")}{shot("menu-flow-group", "The flows from 120 to 145 BPM.")}</div>
</section>

<section>
<h2>13. When something does not work</h2>
{table(["Problem", "What to do"], cls="keep", rows=[
    ("Robot Vocal does not show up in Live", "Check that the plug-in is in the right folder (chapter 2). In Live's Settings, Plug-Ins, turn on the system folders and click Rescan. On a Mac, run the install script."),
    ("The ESPEAK NG voices are silent", "The plug-in folder was not copied whole, and the VOICE page says so. Copy the whole Robot Vocal.vst3 or Robot Vocal.lv2 folder again. On Windows, if Robot Vocal.vst3 in the VST3 folder is a single file, delete it first."),
    ("Robot Vocal does not load on Linux", "It needs a Linux from 2022 or later (glibc 2.35). Type ldd --version in a terminal: the first line ends with the version."),
    ("The lines do not fall on their bars", "The clip in Live is older than the lyrics. Drag the clip again when the lamp under DRAG MIDI CLIP is lit."),
    ("PREVIEW makes no sound", "Stop Live first. PREVIEW only plays while Live stands still."),
    ("A word sounds wrong", "Type it in brackets with its syllables and stress, such as [ro-BOT]."),
    ("A note sounds too long", "Choose the syllable on the STEPS page and press SHORTER."),
])}
</section>

<section class="tables">
<h2>14. Flows</h2>
<p>The BPM column is the tempo range a flow suits best, though every flow works at any tempo. Syllables is how many syllables the flow puts in a bar.</p>
{flows_table()}

<h2>15. Voices</h2>
{voices_table()}

<h2>16. Effects</h2>
<h3>Robot</h3>
{effects_table("robots", "Robot")}
<h3>Motion</h3>
{effects_table("motions", "Motion")}
<h3>Space</h3>
{effects_table("spaces", "Space")}
</section>
"""

STYLE = """
@font-face { font-family: Barlow; src: url("../../assets/fonts/barlow_regular.ttf"); font-weight: 400; }
@font-face { font-family: Barlow; src: url("../../assets/fonts/barlow_medium.ttf"); font-weight: 500; }
@font-face { font-family: Barlow; src: url("../../assets/fonts/barlow_semibold.ttf"); font-weight: 600; }
@font-face { font-family: "Barlow Semi Condensed"; src: url("../../assets/fonts/barlow_semicondensed_semibold.ttf"); font-weight: 600; }
@font-face { font-family: "Barlow Semi Condensed"; src: url("../../assets/fonts/barlow_semicondensed_bold.ttf"); font-weight: 700; }

@page { size: A4; margin: 18mm 17mm 20mm 17mm;
  @bottom-right { content: counter(page); font-family: "Barlow Semi Condensed"; font-size: 9pt; color: #8a857a; }
  @bottom-left { content: "Robot Vocal user manual"; font-family: "Barlow Semi Condensed"; font-size: 9pt; color: #8a857a; } }
@page :first { @bottom-right { content: none; } @bottom-left { content: none; } }

:root { --ink: #1d1b17; --dim: #6b665c; --rule: #d8d2c4; --amber: #ffb000; --panel: #131312; --paper: #ffffff; }
html { background: var(--paper); }
body { font-family: Barlow, sans-serif; font-size: 10.5pt; line-height: 1.5; color: var(--ink); margin: 0; }
h1, h2, h3, .brand, th { font-family: "Barlow Semi Condensed", sans-serif; letter-spacing: 0.04em; }
h2 { font-size: 17pt; font-weight: 700; text-transform: uppercase; margin: 0 0 10pt; padding-bottom: 5pt; border-bottom: 2.5pt solid var(--amber); }
h3 { font-size: 12pt; font-weight: 700; text-transform: uppercase; margin: 14pt 0 4pt; }
section { margin-bottom: 16pt; }
section.page { break-before: page; }
section.cover { padding-top: 30mm; break-after: page; }
h2, h3 { break-after: avoid; }
p, li { orphans: 2; widows: 2; }
.brand { font-size: 13pt; font-weight: 700; letter-spacing: 0.22em; color: var(--dim); }
.cover h1 { font-size: 40pt; font-weight: 700; text-transform: uppercase; margin: 6pt 0; }
.cover .lead { font-size: 14pt; color: var(--dim); margin: 0 0 18pt; }
.cover-shot { width: 100%; border-radius: 4pt; }
.cover .meta { font-size: 10pt; color: var(--dim); margin-top: 14pt; }
p { margin: 0 0 8pt; }
ul, ol { margin: 0 0 8pt; padding-left: 18pt; }
li { margin-bottom: 4pt; }
code { font-family: Consolas, "SF Mono", monospace; font-size: 9pt; background: #f3f0e8; padding: 0.5pt 3pt; border-radius: 2pt; }
.note { background: #f7f4ec; border-left: 3pt solid var(--amber); padding: 6pt 9pt; font-size: 9.5pt; }
figure { margin: 6pt 0 12pt; break-inside: avoid; }
.shot { position: relative; display: inline-block; width: 100%; }
.shot img { width: 100%; display: block; border-radius: 3pt; }
.pair { display: flex; gap: 14pt; align-items: flex-start; break-inside: avoid; }
.pair figure { flex: 1 1 0; min-width: 0; margin: 0; }
.pair .shot { width: auto; }
.pair .shot img { width: auto; max-width: 100%; max-height: 80mm; }
table.keep, div.keep { break-inside: avoid; }
table.flows { table-layout: fixed; }
figcaption { font-size: 9pt; color: var(--dim); margin-top: 4pt; }
.mark { position: absolute; transform: translate(-50%, -50%); width: 12pt; height: 12pt; border-radius: 50%; background: var(--amber);
  color: #1d1b17; font-family: "Barlow Semi Condensed"; font-weight: 700; font-size: 8pt; line-height: 12pt; text-align: center;
  box-shadow: 0 0 0 1.5pt #131312; }
ol.callouts { columns: 2; column-gap: 18pt; font-size: 9.5pt; }
ol.callouts li { break-inside: avoid; }
table { width: 100%; border-collapse: collapse; margin: 4pt 0 12pt; font-size: 9pt; }
thead { display: table-header-group; }
th { text-align: left; font-weight: 700; text-transform: uppercase; font-size: 8.5pt; border-bottom: 1.5pt solid var(--ink); padding: 4pt 5pt; }
td { border-bottom: 0.5pt solid var(--rule); padding: 3.5pt 5pt; vertical-align: top; }
tr { break-inside: avoid; }
table.voices td:first-child { color: var(--dim); white-space: nowrap; }
table.flows td:nth-child(2), table.flows td:nth-child(3) { white-space: nowrap; }
table.flows th:nth-child(1) { width: 24%; } table.flows th:nth-child(2) { width: 10%; } table.flows th:nth-child(3) { width: 10%; }
table.flows th:nth-child(4) { width: 34%; } table.flows th:nth-child(5) { width: 22%; }
table.flows td:first-child, table.voices td:nth-child(2), table.effects td:first-child { font-family: "Barlow Semi Condensed"; font-weight: 600; white-space: nowrap; }
section.tables h2 { break-before: page; }
"""


def main():
    page = f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><title>Robot Vocal user manual</title><style>{STYLE}</style></head>
<body>{BODY}</body></html>"""
    out = HERE / "manual.html"
    out.write_text(page, encoding="utf-8")
    browser = None
    for candidate in (r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe", r"C:\Program Files\Google\Chrome\Application\chrome.exe",
                      "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"):
        if os.path.exists(candidate):
            browser = candidate
            break
    browser = browser or shutil.which("chromium") or shutil.which("google-chrome")
    if browser is None:
        raise SystemExit("No Edge or Chrome found to print the PDF with")
    pdf = HERE / "RobotVocal-Manual.pdf"
    subprocess.run([browser, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", "--run-all-compositor-stages-before-draw",
                    f"--print-to-pdf={pdf}", out.as_uri()], check=True, timeout=120)
    print("wrote", pdf)


if __name__ == "__main__":
    main()
