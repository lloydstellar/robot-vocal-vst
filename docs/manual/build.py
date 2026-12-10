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
    ("plate", (1.12, 0.5), "ROBOT VOCAL", "Click it for the version number and to turn the update check on or off. A newer version is announced next to it (chapter 2)."),
    ("line", (0.5, 0.0), "Line display", "The line that plays, or the line you edit, with its key and its pickup."),
    ("tempo", (1.15, 0.5), "BPM", "Live's tempo, which the lines are rendered at."),
    ("drag", (0.0, 0.5), "DRAG MIDI CLIP", "Drag the song into Live as a clip with one note per line. It reads DRAG AGAIN when the clip in Live no longer fits the lines."),
    ("preview", (0.5, 0.0), "PREVIEW", "Hear the song on an example beat, without a clip."),
    ("steps", (0.0, 0.55), "Step row", "One bar of the line, with the pickup in front. Drag, stretch and tune syllables right here."),
    ("paging", (0.5, -0.75), "LINE and its arrows", "Which line the step row shows. The arrows go to the line before or after."),
    ("pickup", (0.84, -0.75), "PICKUP", "Off: every line starts on its bar line. On: a line may start a few steps early."),
    ("follow", (0.84, -0.75), "FOLLOW", "The step row follows what plays, or stays on the line you edit."),
    ("pages", (0.0, 0.6), "Page tabs", "WORDS, STEPS, FLOW, VOICE, EFFECT and OUT: click a tab to open its page."),
    ("help", (0.0, 0.5), "Help line", "Point at a control and this line says what it does. Point at nothing and it gives the next step."),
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
        return {"x": panel["drag"]["x"], "y": site["y"], "w": 0, "h": site["h"]}
    return panel[key]


def shot(name, caption, callouts=None, width=None):
    """[width]: a share of the page, for a small crop that would look blown up across all of it."""
    marks = ""
    if callouts:
        panel = DATA["panel"]
        for number, (key, (u, v), _, _) in enumerate(callouts, start=1):
            box = panel_box(key)
            x = (box["x"] + u * box["w"]) / panel["width"] * 100
            y = (box["y"] + v * box["h"]) / panel["height"] * 100
            marks += f'<span class="mark" style="left:{x:.2f}%;top:{y:.2f}%">{number}</span>'
    style = f' style="width:{width}"' if width else ""
    return f'<figure><div class="shot"{style}><img src="img/{name}.png" alt="">{marks}</div><figcaption>{caption}</figcaption></figure>'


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


"""Where the update check keeps its setting and the versions it found, shared by all Lloyd Stellar plug-ins."""
UPDATE_CHECK_FILES = [
    ("Windows", r"%APPDATA%\Lloyd Stellar\Update Check.json"),
    ("macOS", "~/Library/Application Support/Lloyd Stellar/Update Check.json"),
    ("Linux", "~/.config/Lloyd Stellar/Update Check.json"),
]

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
<p>It comes with {len(DATA["voices"])} voices, {len(DATA["flows"])} flows (ways to place the syllables in the bar) and effects such as vocoders, talkboxes and delays. Your DAW can automate the voice, the flow, the effects and more.</p>
<p>Robot Vocal is free and open source, under the GNU General Public License, version 3. The source code is at <code>github.com/lloydstellar/robot-vocal-vst</code>. It is built with eSpeak NG, Flite, CMUdict, the speech chip tables from MAME, whackintalk, the JUCE framework (AGPL-3.0) and the Barlow and DSEG fonts. Their licences are in the <code>licenses</code> folder of the download, next to <code>LICENSE.txt</code>.</p>
</section>

<section>
<h2>2. Installation</h2>
<p>Robot Vocal is a VST3 plug-in on Windows, a VST3 and an Audio Unit on macOS, and a VST3 and an LV2 on Linux. Installing it means putting the plug-in in the folder where your DAW looks for plug-ins.</p>

<h3>Windows</h3>
<ol class="steps">
  <li>Close Ableton Live.</li>
  <li>Unzip the download. You get a folder with <code>Robot Vocal.vst3</code>, this manual, <code>INSTALL.txt</code> and the licences.</li>
  <li>Copy the folder <code>Robot Vocal.vst3</code> to <code>C:\\Program Files\\Common Files\\VST3</code>. Windows asks for permission to copy to this folder: click <b>Continue</b>.</li>
  <li>Start Live. Open <b>Settings</b> (Ctrl+,), go to <b>Plug-Ins</b> and turn on <b>Use VST3 Plug-In System Folders</b>.</li>
  <li>If Robot Vocal does not show up under <b>Plug-Ins</b> in Live's browser, click <b>Rescan</b> in the same settings.</li>
</ol>
<p class="note"><code>Robot Vocal.vst3</code> is a folder, not a single file. Copy the whole folder: the ESPEAK NG voices read their data from inside it.</p>

<h3>macOS</h3>
<p>The download works on Apple Silicon and Intel Macs with macOS 11 or later. It holds an installer that puts the VST3 and the Audio Unit in the plug-in folders of your Mac, for every user.</p>
<ol class="steps">
  <li>Close Ableton Live.</li>
  <li>Unzip the download. You get a folder with <code>Install Robot Vocal.pkg</code>, this manual, <code>INSTALL.txt</code> and the licences.</li>
  <li>Double-click <code>Install Robot Vocal.pkg</code>. The installer is not registered with Apple, so the first time macOS stops it with a message such as &ldquo;Install Robot Vocal.pkg Not Opened&rdquo;. Click <b>Done</b> (or <b>OK</b>). How to open it anyway is in the box below.</li>
  <li>Click <b>Continue</b> and <b>Install</b>, and enter the password you log in to your Mac with. Click <b>Close</b> when it is done.</li>
  <li>Start Live. If Robot Vocal does not show up under <b>Plug-Ins</b>, open <b>Settings</b> (Cmd+,), go to <b>Plug-Ins</b>, turn on <b>Use VST3 Plug-In System Folders</b> and, for the Audio Unit, <b>Use Audio Units</b>, and click <b>Rescan</b>.</li>
</ol>
<div class="keep"><p><b>Opening the installer the first time.</b> On macOS 15 (Sequoia) or later: open the Apple menu &gt; <b>System Settings</b> &gt; <b>Privacy &amp; Security</b> and scroll down to Security. It says that &ldquo;Install Robot Vocal.pkg&rdquo; was blocked. Click <b>Open Anyway</b>, enter your password and click <b>Open Anyway</b> once more. On macOS 14 (Sonoma) or earlier: hold Control, click the installer, choose <b>Open</b> and click <b>Open</b> in the message.</p></div>
<div class="keep"><p>The installer puts the plug-ins here:</p>
{table(["Plug-in", "Folder"], cls="keep", rows=[("Robot Vocal.vst3", "/Library/Audio/Plug-Ins/VST3"), ("Robot Vocal.component", "/Library/Audio/Plug-Ins/Components")])}</div>
<p class="note">Version 0.1 was installed with a script in the Library folder of your home folder (<code>~/Library/Audio/Plug-Ins</code>). The installer removes that copy, so Live does not see Robot Vocal twice. To update, run the installer of the new version. To uninstall, choose <b>Go &gt; Go to Folder</b> (Cmd+Shift+G) in the Finder, type <code>/Library/Audio/Plug-Ins</code> and drag <code>Robot Vocal.vst3</code> (in VST3) and <code>Robot Vocal.component</code> (in Components) to the Bin.</p>

<h3>Linux</h3>
<p>The download works on 64-bit Linux on an Intel or AMD processor, from 2022 or later: Ubuntu 22.04, Linux Mint 21, Debian 12, Fedora 36 or newer, or a rolling distribution such as Arch. ARM computers, such as a Raspberry Pi, cannot run it.</p>
<p>Live does not run on Linux. Robot Vocal works in DAWs that load VST3 plug-ins, such as Bitwig Studio, Reaper, Ardour, Renoise and Tracktion Waveform, or LV2 plug-ins, such as Ardour, Carla and Qtractor. Chapter 6 says what DRAG MIDI CLIP gives you there.</p>
<ol class="steps">
  <li>Close your DAW.</li>
  <li>Unpack the download. You get a folder with <code>Robot Vocal.vst3</code>, <code>Robot Vocal.lv2</code>, <code>install.sh</code>, this manual, <code>INSTALL.txt</code> and the licences.</li>
  <li>Open a terminal in that folder and type <code>bash install.sh</code>.</li>
  <li>Start your DAW. If Robot Vocal does not show up, let the DAW scan for new plug-ins.</li>
</ol>
<div class="keep"><p>The script copies the plug-ins to these folders in your home folder. You can also copy them there yourself:</p>
{table(["Plug-in", "Folder"], cls="keep", rows=[("Robot Vocal.vst3", "~/.vst3"), ("Robot Vocal.lv2", "~/.lv2")])}</div>
<p class="note">Robot Vocal needs ALSA, FreeType, Fontconfig and the X11 libraries. Every Linux desktop has them. On Wayland, its window opens through XWayland, which most desktops start on their own. Both plug-ins are folders: copy them whole, as the ESPEAK NG voices read their data from inside them. In a DAW that loads both formats, such as Ardour, use one of the two.</p>

<h3>Updates</h3>
<p>When you open its panel, Robot Vocal asks lloydstellar.nl whether there is a newer version. It asks at most once a day, for all Lloyd Stellar plug-ins on your computer together. If there is one, a notice at the top of the panel, next to ROBOT VOCAL, names the new version and the one you have. Click it to open the Robot Vocal page, where the download is. Updates are free. Robot Vocal never downloads or installs anything by itself.</p>
{shot("update", "The notice of a newer version, next to ROBOT VOCAL.", width="70%")}
<p>The request carries no ID, no settings and nothing about your music, only what every web request carries: your IP address and the name of the program that asks. lloydstellar.nl does not log it. Without an internet connection nothing happens, and Robot Vocal tries again an hour later. On your computer it keeps one small file with your setting, the time of the next check and the versions it found:</p>
{table(["System", "File"], cls="keep", rows=UPDATE_CHECK_FILES)}
<p>To turn the check off, click <b>ROBOT VOCAL</b> at the top left of the panel and untick <b>CHECK FOR UPDATES</b>. The setting counts for all Lloyd Stellar plug-ins. Setting the environment variable <code>LLOYDSTELLAR_NO_UPDATE_CHECK</code> to 1 turns it off as well.</p>
</section>

<section>
<h2>3. Quick start</h2>
<ol class="steps">
  <li>Make a MIDI track in Live and drag Robot Vocal onto it from <b>Plug-Ins</b> in the browser. The panel opens with four lines of example lyrics.</li>
  <li>Type your own lyrics on the <b>WORDS</b> page: one rap line per line.</li>
  <li>Choose a flow on the <b>FLOW</b> page and a voice on the <b>VOICE</b> page: click a folder on the left, then a flow or a voice on the right.</li>
  <li>Press <b>PREVIEW</b> while Live stands still. You hear your lyrics on an example beat at the tempo of your set.</li>
  <li>Drag the amber <b>DRAG MIDI CLIP</b> key into the arrangement, onto the Robot Vocal track.</li>
  <li>Press play in Live.</li>
</ol>
<p class="note">Not sure what a control does? Point at it, and the help line at the bottom of the panel tells you. When you point at nothing for a moment, the help line says what to do next.</p>
</section>

<section>
<h2>4. How the lines play</h2>
<p>Every line of the lyrics is a key. The first line is C1, the second C#1, the third D1, and so on up the keyboard. You can move the first key on the OUT page.</p>
<ul>
  <li><b>A line starts on a bar line.</b> A note plays its line from the first bar line after the note starts. Until that bar line comes, the lamp of the line in the list of keys on the WORDS page blinks: the line is waiting, nothing is wrong.</li>
  <li><b>Let go to stop.</b> When the note stops, the line finishes the syllable it is in.</li>
  <li><b>Hold on to go on.</b> If you hold a note past the end of its line, the next line follows, up to a blank line in the lyrics.</li>
</ul>
<h3>PICKUP</h3>
<p>Rappers often start a line with a short word before the bar line, such as "I" in "I am the voice of the machine". This is the pickup. The <b>PICKUP</b> switch above the four pickup keys sets whether Robot Vocal does this too. New songs start with PICKUP off.</p>
<ul>
  <li><b>Off</b>: every line starts on its bar line, and the flow fits all its words in its bar. In the MIDI clip, each note runs from the bar line of its line to the bar line of the next one.</li>
  <li><b>On</b>: a line may start a few 16th notes before its bar line. Its note in the MIDI clip starts a beat early, to give the pickup room. A note that starts right on the bar line plays the line without its pickup.</li>
</ul>
<p>On the step row, the four keys on the left, under the PICKUP switch, are the last four 16th notes of the bar before the line. With PICKUP off they are dark. The keys in the color groups are the 16 steps of the bar.</p>
<p>When you switch PICKUP, the lines move, so drag the MIDI clip again (chapter 6).</p>
<h3>Changes while the song plays</h3>
<p>Robot Vocal renders the song again after every change. A click on the panel is heard as soon as the new version is ready, also in a line that is playing: it goes over to the new version where it is. Typing waits until you stop for a quarter of a second, so the song is not rendered again for every letter.</p>
<p class="note">Robot Vocal reports a latency of 150 ms to Live. This lets the consonants before a beat sound before it. Live compensates for it automatically.</p>
</section>

<section>
<h2>5. The panel</h2>
{shot("panel", "The panel, with the WORDS page open.", CALLOUTS)}
{callout_list()}
<p>To make the window bigger or smaller, drag its bottom right corner, or choose a size on the OUT page. A new Robot Vocal opens at the size you chose last, and smaller if that does not fit the screen. Your Live set keeps the size of each Robot Vocal in it.</p>
</section>

<section>
<h2>6. The MIDI clip and PREVIEW</h2>
{shot("actions", "The drag key after the lines changed, with PREVIEW on: it reads DRAG AGAIN and its lamp blinks.")}
<h3>DRAG MIDI CLIP</h3>
<p>Drag this key into the arrangement or into a clip slot. You get a clip with one note for every line. How the notes lie depends on the PICKUP switch (chapter 4).</p>
<ul>
  <li><b>PICKUP off</b>: each note runs from the bar line of its line to the bar line of the next line. The clip is the song, and it loops as a whole.</li>
  <li><b>PICKUP on</b>: the note of a line with a pickup starts a beat before its bar line. The clip starts with one bar of silence, in which the pickup of the first line comes in. After that, the clip loops the song from the bar line of the first line. The pickup of the first line is also in the last beat of the loop, so the loop runs on without a gap.</li>
</ul>
<p>To make the song repeat in the arrangement, drag the right edge of the clip further to the right.</p>
<p>When you change the lyrics, the flow or PICKUP, the lines may move, and the clip in Live no longer fits them. Robot Vocal shows this in three places: the amber key reads <b>DRAG AGAIN</b> and its red lamp blinks, <b>THE MIDI CLIP IS OUT OF DATE</b> stands under it, and the help line says what to do. Drag the key onto the track again and delete the old clip. Once the new clip is in, the key reads DRAG MIDI CLIP again.</p>
<h3>In other DAWs</h3>
<p>Outside Live, such as in Bitwig Studio, Reaper or any DAW on Linux, DRAG MIDI CLIP gives you a MIDI file with the same notes. Drag it onto the Robot Vocal track. The file plays the song once. A MIDI file cannot say where a loop starts. With PICKUP off that does not matter: loop the whole clip. With PICKUP on, the file starts with the bar of silence and the first pickup, so loop the clip from its second bar. DRAG AGAIN works the same as in Live.</p>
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
<p>The list on the right, <b>MIDI KEY OF EACH LINE</b>, shows the key that plays each line, and how the line is placed: its pickup, <b>MOVED</b> when you moved syllables by hand, the name of its own flow if it has one, and <b>END</b> at the end of a block. Click a line to see it on the step row. The lamp in front of a line is lit while the line plays, and blinks while it waits for its bar line.</p>
<p>When you change the words of a line, what you did to it by hand stays. Syllables that are still in the line keep their step, note, length and stutter. A new syllable goes where the flow puts it, between the others.</p>
<h3>Lines that do not fit in a bar</h3>
{shot("words-past-the-bar", "The first line is too long for one bar: the words after \"machine,\" are red.")}
<p>Every line has its own key and plays in one bar. When the words of a line do not fit in that bar, the WORDS page shows it: the words that do not fit are red.</p>
<p>As soon as you change such a line, Robot Vocal moves the red words to a new line. That happens when you type a space or Enter after them, paste text into the line or join it with the next one. It splits between two words, never inside a word, the way a word processor moves a word to the next line. The new line gets the next key, and the lines after it each move one key up. The help line says which key the new line got. Press Ctrl+Z (Cmd+Z on a Mac) to undo it. A word you are still typing at the end of the line stays where it is until you type the space after it.</p>
<ul>
  <li>A line can also turn red later, when you choose a flow that fits fewer syllables in a bar or when the tempo changes. Its text then stays as it is, so no line gets another key, and the flow squeezes the line into its bar. Change the line, or press Enter before the red words, to give them a line of their own.</li>
  <li>When lines are added, drag the MIDI clip again (chapter 6).</li>
</ul>
</section>

<section>
<h2>8. The STEPS page</h2>
{shot("page-steps", "The STEPS page with the syllable \"voice\" chosen on the step row.")}
<p>On this page you change one syllable: when it starts, how long it sounds, a stutter and its note.</p>
<ol class="steps">
  <li>Click a syllable on the step row. A ring shows it is chosen, and its name, step and note appear at the top of the page.</li>
  <li><b>EARLIER</b> and <b>LATER</b> move it one step. The other syllables of the line stay where they are. You can also click an empty step: the chosen syllable moves there, as long as it fits between the syllables before and after it.</li>
  <li><b>SHORTER</b> and <b>LONGER</b> set how many steps it sounds. The bar under the steps after a syllable shows how long it sounds. A syllable can sound up to the next syllable. For a longer note, move the next syllable later.</li>
  <li><b>STUTTER</b> repeats the start of the syllable 2, 4 or 8 times: ro-ro-ro-robot. The repeats always end before the next syllable starts. When there is little room they get shorter, and with no room at all the syllable sounds without them.</li>
  <li>Click a key on the keyboard under <b>NOTE</b> to give the syllable a note of its own, for a melody. The key with the dot is the note the voice raps on, set with NOTE IT RAPS ON on the VOICE page. Click that key to put the syllable back on it.</li>
</ol>
<p class="note">On its own, a flow lets a syllable sound 2 steps at most, and 3 at the end of a phrase. Only LONGER makes it longer. With PICKUP off, a syllable cannot move before the bar line of its line.</p>
<h3>On the step row itself</h3>
<p>You can also change a syllable right on the step row, without the keys of this page:</p>
<ul>
  <li>Drag a syllable to another step to move it.</li>
  <li>Drag the right edge of a syllable to set how long it sounds.</li>
  <li>Turn the mouse wheel over a syllable to move its note up or down, a semitone for each notch. A syllable with a note of its own shows that note on its key.</li>
</ul>
<p>Each of these opens the STEPS page with the syllable chosen, so you can go on with the keys there.</p>
<p>When the song has a key (chapter 10), the keyboard on this page shows it: white keys outside the key are darker, black keys in the key are lighter.</p>
<p class="note">Choosing another flow on the FLOW page places every line again: the syllables you moved go back to what the new flow does. Choose the flow first, then move syllables. REFLOW on the FLOW page puts the syllables of one line back.</p>
<h3>Paging through the lines</h3>
<p>The step row shows one line at a time. Above the steps it says which: <b>LINE 1 OF 4</b>. The two arrow keys in front of it go to the line before and the next line. You can also click a line in the list on the WORDS page.</p>
<p>The <b>FOLLOW</b> switch above the step row decides what the step row shows while Live plays. On, it follows the line and bar that play. Off, it stays on the line you are editing. A click on an arrow key while Live plays switches FOLLOW off, so the step row stays where you paged to.</p>
</section>

<section>
<h2>9. The FLOW page</h2>
{shot("page-flow", "The FLOW page with ROBOT 8THS, in the folder of 120 to 145 BPM.")}
<p>The flow decides where the syllables of each line fall in its bar. The flows are in four folders, by the tempo they suit best. Click a folder on the left to see its flows on the right, then click a flow. The lit flow is the one the song uses, and its name also stands next to its folder. Under the list, the page says how many syllables the flow fits in a bar and which tempos it suits. Point at a flow and the help line tells you the same before you choose it.</p>
<p>Choosing another flow places every line again, also the syllables you moved by hand. So choose the flow first, then move syllables. Chapter 17 lists every flow.</p>
<h3>All lines</h3>
<ul>
  <li><b>LAID BACK</b> lets each vowel land a little after its step, by a share of the consonants before it, for a looser feel. <b>ON THE BEAT</b> puts every vowel right on its step, where robot voices sound tightest. New songs start there.</li>
  <li><b>SYLLABLE LENGTH</b> sets how long each syllable sounds within its steps: at 50 % short and choppy, at 100 % held up to the next step. <b>FROM FLOW</b> does what the flow does.</li>
</ul>
<h3>One line</h3>
<p>On the right, under the name of the line you are editing:</p>
<ul>
  <li><b>FLOW OF THIS LINE</b> gives the line a flow of its own. <b>SAME AS SONG</b> uses the flow chosen in the list.</li>
  <li><b>REFLOW</b> lets the flow place the line again, so syllables you moved by hand go back. Its lamp is lit while syllables of the line are moved by hand.</li>
</ul>
</section>

<section>
<h2>10. The VOICE page</h2>
{shot("page-voice", "The VOICE page with a voice of the FORMANT bank, in the key of E minor.")}
<p>The voices come in six banks, one for each kind of voice machine. The banks are the folders on the left: click one to see its voices on the right, then click a voice. The lit voice is the one the song uses, and its name also stands next to its bank. The line under the list tells you what the voice sounds like.</p>
{shot("page-voice-espeak", "A voice of the ESPEAK NG bank.")}
<ul>
  <li><b>NOTE IT RAPS ON</b> is the note the voice raps on, from C0 to C5. <b>ITS OWN</b> uses the note the voice was made for. On the STEPS page this note is the key with the dot.</li>
  <li><b>KEY OF THE SONG</b> is the key of your song (see below).</li>
</ul>
<h3>KEY OF THE SONG</h3>
<p>Some voices and effects add notes of their own: a singing voice sings a little tune, a vocoder plays a chord, a comb filter rings. These notes can clash with the key of your song. KEY OF THE SONG keeps them in it.</p>
<p>Choose the key of your song from the list. A major key and its minor key have the same notes, so they share a choice: for a song in E minor, choose <b>G MAJOR / E MINOR</b>. With <b>NONE</b>, as in a new song, nothing is held to a key.</p>
<p>In a key:</p>
<ul>
  <li>the tunes the singing voices sing by themselves move to the nearest note of the key;</li>
  <li>with NOTE IT RAPS ON set to ITS OWN, the note of the voice moves into the key;</li>
  <li>BRAZEN HEAD II takes the third and the fifth of its chords from the key;</li>
  <li>TIN CAN and TIGHT DELAY ring on a note of the key.</li>
</ul>
<p>Notes you choose yourself stay as they are: NOTE IT RAPS ON, when it is set to a note, and the notes you give syllables on the STEPS page.</p>
</section>

<section>
<h2>11. The EFFECT page</h2>
{shot("page-effect", "The EFFECT page with an effect of each kind, and how much of each.")}
<p>The effects are in three folders, one for each kind. The song has one effect of each kind: the lit one in each folder, whose name also stands next to the folder. Click a folder to see its effects, then click an effect.</p>
<ul>
  <li><b>ROBOT</b> is the effect on the voice itself: vocoders, talkboxes, a speech chip and more. The vocoders and talkboxes play on the note set on the VOICE page.</li>
  <li><b>MOTION</b> comes after the robot: ensembles, filter sweeps, beat repeats, panning.</li>
  <li><b>SPACE</b> is the room around the voice: delays on the beat and plate reverbs.</li>
</ul>
<p>The tables at the end of this manual describe every effect. New songs start without effects: the voices sound robotic on their own.</p>
<h3>How much of each</h3>
<p>Under each effect you set how much of it you hear, in percent. At 100 an effect sounds as it is made, which is where every amount starts. Without an effect, its amounts are dark.</p>
<ul>
  <li><b>ROBOT MIX</b>, 0 to 100: how much of the robot you hear. At 0 you hear the bare voice, at the level of the robot.</li>
  <li><b>MOTION DEPTH</b>, 0 to 100: how much of the movement you hear. At 0 there is no movement.</li>
  <li><b>SPACE MIX</b>, 0 to 200: how loud the delay or reverb is. At 200 it is twice as loud as made.</li>
  <li><b>SPACE TIME</b>, 25 to 400: how long the delay or reverb rings. A delay gives more or fewer echoes, still on the beat. A plate gets a longer or shorter tail.</li>
</ul>
</section>

<section>
<h2>12. The OUT page</h2>
{shot("page-out", "The OUT page.")}
<ul>
  <li><b>FIRST KEY</b> is the key that plays the first line. The keys above it play the lines after it.</li>
  <li><b>DRAG KEY NAMES</b> makes a MIDI Effect Rack for Live. Drag it onto the MIDI track, to the left of Robot Vocal. Live's piano roll then shows the words of each line on its key. Drag it again after you change the lyrics. Other DAWs cannot open the rack, so there the key is grey.</li>
  <li><b>DRAG AUDIO</b> gives you the song as a WAV file at the tempo of your set. It is the loop of the MIDI clip, starting on the bar line of the first line. Drag it onto an audio track.</li>
  <li><b>SIZE</b> sets the size of the window. New windows open at the size you chose last.</li>
</ul>
<p>The text under the keys sums up how notes start and stop the lines, for the PICKUP setting of the song.</p>
</section>

<section>
<h2>13. Displays and lists</h2>
<p>Every display with arrows next to it, such as NOTE IT RAPS ON or SPACE MIX, can be set in three ways:</p>
<ul>
  <li>Click the arrows for the choice before or after.</li>
  <li>Turn the mouse wheel over the display, or drag on it: up or to the right for the next choice, down or to the left for the one before. It stops at the first and the last choice.</li>
  <li>Click the display to open its list.</li>
</ul>
<p>The lists on the FLOW, VOICE and EFFECT pages work like folders on a computer: click a folder on the left, then an item on the right. The lit item is the current choice.</p>
</section>

<section>
<h2>14. Automation</h2>
<p>Your DAW can automate the settings of the song, show them in its own view of the plug-in and, in DAWs that have it, randomize them. You find them where your DAW lists the parameters of a plug-in, such as the automation lanes of the track in Live.</p>
{table(["Parameter", "Values", "On the panel"], cls="keep", rows=[
    ("Level", "-60 to +6 dB", "Not on the panel: the volume of Robot Vocal"),
    ("Voice", f"The {len(DATA['voices'])} voices", "The VOICE page"),
    ("Flow", f"The {len(DATA['flows'])} flows", "The FLOW page"),
    ("Robot", f"The {len(DATA['robots'])} robots, DRY first", "ROBOT on the EFFECT page"),
    ("Motion", f"The {len(DATA['motions'])} motions, NONE first", "MOTION on the EFFECT page"),
    ("Space", f"The {len(DATA['spaces'])} spaces, NONE first", "SPACE on the EFFECT page"),
    ("Note It Raps On", "Its Own, C0 to C5", "NOTE IT RAPS ON on the VOICE page"),
    ("Laid Back", "0 to 40 %", "LAID BACK on the FLOW page"),
    ("Syllable Length", "From Flow, 50 to 100 %", "SYLLABLE LENGTH on the FLOW page"),
    ("Robot Mix", "0 to 100 %", "ROBOT MIX on the EFFECT page"),
    ("Motion Depth", "0 to 100 %", "MOTION DEPTH on the EFFECT page"),
    ("Space Mix", "0 to 200 %", "SPACE MIX on the EFFECT page"),
    ("Space Time", "25 to 400 %", "SPACE TIME on the EFFECT page"),
])}
<p>A parameter and its display on the panel are one setting: change one and the other follows. A flow chosen by automation places every line again, as one chosen on the FLOW page does.</p>
<p>Every change makes Robot Vocal render the song again. It waits until the parameter has stood still for a quarter of a second, so a ramp is rendered once, at its last value. Rendering then takes a moment. Automation works best as a step at the start of a part of the song, such as another voice in the chorus or more delay on the last line. Put the step a beat before you want to hear it.</p>
</section>

<section>
<h2>15. Songs made with version 0.1</h2>
<p>A Live set saved with Robot Vocal 0.1 sounds the same in this version. Its songs keep PICKUP on, so their lines start where they did and their MIDI clips still fit. The amounts on the EFFECT page start at 100, which is the effect as it was, and KEY OF THE SONG starts at NONE.</p>
<p>Robot Vocal does not split their lines by itself either: when a line runs past its bar, its words turn red, but the lyrics stay as they are, so every line keeps its key. Press Enter yourself where you want a new line.</p>
<p>Their lines also keep the bars they had. A line of two bars or more shows all its bars small above the step row, with <b>BAR 2 OF 2</b> after LINE 1 OF 4. A mark is a syllable, taller when it is stressed, and a thin line is a held note. Click a bar there to see it on the step row. The arrow keys go through the bars of such a line before they go on to the next line. In new songs every line is one bar.</p>
<p>STUTTER plays as it did in 0.1 too: its repeats have a fixed length and can run into the next syllable. In new songs they end before it.</p>
<p>Everything else in this manual works in those songs too. To have their lines start on the bar lines, turn PICKUP off and drag the clip again.</p>
</section>

<section>
<h2>16. When something does not work</h2>
{table(["Problem", "What to do"], cls="keep", rows=[
    ("Robot Vocal does not show up in Live", "Check that the plug-in is in the right folder (chapter 2). In Live's Settings, Plug-Ins, turn on the system folders and click Rescan. On a Mac, run the installer again."),
    ("The ESPEAK NG voices are silent", "The plug-in folder was not copied whole, and the VOICE page says so. Copy the whole Robot Vocal.vst3 or Robot Vocal.lv2 folder again. On Windows, if Robot Vocal.vst3 in the VST3 folder is a single file, delete it first."),
    ("Robot Vocal does not load on Linux", "It needs a Linux from 2022 or later (glibc 2.35). Type ldd --version in a terminal: the first line ends with the version."),
    ("The lines do not fall on their bars", "The clip in Live is older than the lyrics. When the drag key reads DRAG AGAIN, drag it onto the track again (chapter 6)."),
    ("Lines start before the bar line, or notes in the clip overlap", "PICKUP is on. Turn it off above the four pickup keys and drag the clip again."),
    ("A line starts later than its note", "A line waits for the next bar line. Its lamp in the list of keys on the WORDS page blinks while it waits. Start the note before the bar line."),
    ("An automated change comes late", "Robot Vocal renders the song again after each change. Put the change a beat earlier, as a step, not a ramp (chapter 14)."),
    ("The syllables I moved went back", "Another flow was chosen, on the FLOW page or by automation. It places every line again. Choose the flow first, then move syllables."),
    ("PREVIEW makes no sound", "Stop Live first. PREVIEW only plays while Live stands still."),
    ("A word sounds wrong", "Type it in brackets with its syllables and stress, such as [ro-BOT]."),
    ("A line was split in two while I typed", "Its words ran past the bar of the line (chapter 7). Press Ctrl+Z (Cmd+Z on a Mac) to undo it, or make the line shorter."),
    ("A stutter cuts off the next syllable", "The song was made with 0.1, which keeps its old stutters (chapter 15). Move the next syllable a step later, or turn STUTTER off."),
    ("A note sounds too long", "Choose the syllable on the STEPS page and press SHORTER, or drag its right edge on the step row."),
    ("A voice or an effect plays notes outside the key of the song", "Choose the key with KEY OF THE SONG on the VOICE page (chapter 10)."),
])}
</section>

<section class="tables">
<h2>17. Flows</h2>
<p>The BPM column is the tempo range a flow suits best, though every flow works at any tempo. Syllables is how many syllables the flow puts in a bar.</p>
{flows_table()}

<h2>18. Voices</h2>
{voices_table()}

<h2>19. Effects</h2>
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
