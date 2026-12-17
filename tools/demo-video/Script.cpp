#include "Script.h"

#include "dsp/Effect.h"
#include "engine/LiveClip.h"
#include "voice/VoiceEngine.h"

#include <iostream>

namespace script
{
    namespace
    {
        namespace ids = songState::ids;
        using Rect = juce::Rectangle<float>;

        /** Typed over the first lyrics on camera, line by line: robot lines of seven syllables, a bar each. Then a fifth line is added. */
        const char* const typedLines[] { "Plug me in and count to four", "Chrome and wire, I never tire", "Feed the beat into my core",
            "Robot vocal, rap some more" };
        const char* const addedLine = "Boot me up and lock the door";
        /** Lines of their own for the flows at other tempos, a bar each. */
        const char* const boomBapLine = "Copper veins and a neon brain";
        const char* const oldSchoolLine = "Lights go low, my circuits glow";
        const char* const halfTimeLines = "Signal strong, I am online\nZero and one, I keep the time";

        /** The typed lyrics with the added line. */
        juce::String typedLyrics()
        {
            juce::StringArray lines (typedLines, static_cast<int> (std::size (typedLines)));
            lines.add (addedLine);
            return lines.joinIntoString ("\n");
        }

        /**
         * Heard time at a tempo, from a cut: the bar line of the line the cut
         * starts on comes a lead-in after it. A line's note comes a beat before
         * its bar line, heard a latency later, and takes the score rendered by
         * then: a change for the line on bar N lands in time by before (N).
         */
        struct Clock
        {
            double start = 0.0, bpm = 135.0;
            double beat (double b) const { return start + Film::leadIn + b * 60.0 / bpm; }
            double bar (double n) const { return beat (4.0 * n); }
            double before (double n) const { return beat (4.0 * n - 1.5); }
        };

        /** Says so when an edit for a line is done after [deadline]: the line would play without it. */
        void check (double done, double deadline, const char* what)
        {
            if (done > deadline)
                std::cerr << "warning: " << what << " is done at " << done << " s, after " << deadline << " s" << std::endl;
        }

        /*
         * The parts of the panel the tiles show, in the panel's own units (1000
         * by 660). The tiles are as wide as the frame allows, one under the other.
         */
        /** The line that sounds, on the display, with its number and key under it. */
        const Rect lineDisplay { 334.0f, 50.0f, 470.0f, 72.0f };
        /** The step row's labels, lamps, keys and numbers: the first eight steps of the bar, and the last eight with FOLLOW. */
        const Rect firstSteps { 218.0f, 124.0f, 388.0f, 112.0f }, lastSteps { 594.0f, 124.0f, 388.0f, 112.0f };
        /** The first five lines of the lyrics, and the keys of five lines. */
        const Rect lyrics { 44.0f, 318.0f, 300.0f, 108.0f };
        const Rect keyList { 575.0f, 318.0f, 390.0f, 132.0f };
        /** A browser's folders and its first column. */
        const Rect browser { 28.0f, 312.0f, 417.0f, 166.0f };
        const Rect flowBrowser { 28.0f, 312.0f, 417.0f, 160.0f };
        /** ROBOT MIX and MOTION DEPTH. */
        const Rect amounts { 36.0f, 538.0f, 460.0f, 70.0f };
        /** The keyboard of the STEPS page from D2 to B2, the notes "rap" goes through. */
        const Rect keyboard { 394.0f, 398.0f, 258.0f, 104.0f };
        /** The tempo, and the lamp that lights while the plugin renders. */
        const Rect tempo { 770.0f, 8.0f, 212.0f, 42.0f };
        /** DRAG MIDI CLIP and PREVIEW, and the notice under them. */
        const Rect mainKeys { 20.0f, 48.0f, 310.0f, 74.0f };

        constexpr float tilesTop = 640.0f, tileGap = 32.0f, tileWidth = 1000.0f;

        Film::Shot stack (std::initializer_list<Rect> cameras)
        {
            Film::Shot shot;
            float y = tilesTop;
            for (const auto& camera : cameras)
            {
                const float h = camera.getHeight() * tileWidth / camera.getWidth();
                shot.push_back ({ { (Film::width - tileWidth) / 2.0f, y, tileWidth, h }, camera });
                y += h + tileGap;
            }
            return shot;
        }

        /** [camera] moved to the right as far as it takes to show [area]. */
        Rect showing (Rect camera, Rect area) { return camera.withX (juce::jmax (camera.getX(), area.getRight() + 16.0f - camera.getWidth())); }

        struct Voice
        {
            juce::String bank, id;
        };

        Voice voice (const juce::String& name)
        {
            for (const auto& v : rv::VoiceRegistry::standard()->all())
                if (name == juce::String (v.name))
                    return { v.engine, v.id };
            jassertfalse;
            return {};
        }

        juce::String presetId (const std::vector<rv::RobotPreset>& list, const juce::String& name)
        {
            for (const auto& p : list)
                if (name == juce::String (p.name))
                    return p.id;
            jassertfalse;
            return {};
        }

        /** An item of the EFFECT page's browser: its folder and the preset's id. */
        juce::String effectItem (const char* folder, const std::vector<rv::RobotPreset>& list, const juce::String& name)
        {
            return juce::String (folder) + "/" + presetId (list, name);
        }

        /** Sets the song for a part of the film: flow, voice and effects. */
        void setSound (juce::ValueTree song, const char* flow, const char* voiceName, const char* robot, const char* motion, const char* space)
        {
            songState::clearPlacements (song);
            song.setProperty (ids::flow, flow, nullptr);
            song.setProperty (ids::voice, voice (voiceName).id, nullptr);
            song.setProperty (ids::effect, presetId (rv::robotPresets::robots(), robot), nullptr);
            song.setProperty (ids::motion, presetId (rv::robotPresets::motions(), motion), nullptr);
            song.setProperty (ids::space, presetId (rv::robotPresets::spaces(), space), nullptr);
        }

        Film::Target itemOf (Film& film, Browser& b, const juce::String& id)
        {
            return [&film, &b, id] { return film.panel().getLocalArea (&b, b.itemArea (id)).toFloat().getCentre(); };
        }

        Film::Target folderOf (Film& film, Browser& b, const juce::String& folder)
        {
            return [&film, &b, folder] { return film.panel().getLocalArea (&b, b.folderArea (folder)).toFloat().getCentre(); };
        }

        /** Where an item of [b] shows while its folder is open; the folder open before opens again. */
        Rect itemArea (Film& film, Browser& b, const juce::String& folder, const juce::String& id)
        {
            const auto opened = b.openedFolder();
            b.openFolder (folder);
            const auto area = film.panel().getLocalArea (&b, b.itemArea (id)).toFloat();
            b.openFolder (opened);
            return area;
        }

        /** A point on the key of step [slot] of the bar, [along] its width: the step row has no pickup in this song. */
        Film::Target stepKey (Film& film, int slot, float along = 0.5f)
        {
            return [&film, slot, along] {
                auto& row = *film.all<StepRow>().front();
                const auto key = row.keyArea (4 + slot);
                return film.panel().getLocalPoint (&row, juce::Point<float> (key.getX() + key.getWidth() * along, key.getCentreY()));
            };
        }
    }

    std::vector<Part> parts()
    {
        return { { 135.0, "robot8", typedLyrics() }, { 90.0, "boombap", boomBapLine }, { 112.0, "couplet", oldSchoolLine },
            { 150.0, "halftime", halfTimeLines } };
    }

    double write (Film& film)
    {
        auto song = film.plugin().song();
        const auto firstLines = juce::StringArray::fromLines (songState::defaultLyrics());
        auto& voices = *film.all<Browser> (film.all<VoicePage>().front()).front();
        auto& effects = *film.all<Browser> (film.all<EffectPage>().front()).front();
        auto& flows = *film.all<Browser> (film.all<FlowPage>().front()).front();
        auto& robotMix = *film.selector ("ROBOT MIX", film.all<EffectPage>().front());
        auto& dragKey = *film.key ("DRAG MIDI CLIP");
        auto& follow = *film.key ("FOLLOW");
        const auto showPage = [&film] (double time, const char* tab) { film.at (time, [&film, tab] { film.key (tab)->triggerClick(); }); };

        /* the lyrics over the line that sounds and the step row, and the same with the keyboard of the STEPS page instead */
        using ShotOfHalf = std::function<Film::Shot (bool lastHalf)>;
        const ShotOfHalf wordsShot = [] (bool lastHalf) { return stack ({ lyrics, lineDisplay, lastHalf ? lastSteps : firstSteps }); };
        const ShotOfHalf stepsShot = [] (bool lastHalf) { return stack ({ lineDisplay, lastHalf ? lastSteps : firstSteps, keyboard }); };
        /* the step row goes from its first half to its last half as the lamp does, and back on the bar line */
        const auto followLamp = [&film] (const Clock& c, int fromBar, int toBar, const ShotOfHalf& shotOf) {
            for (int n = fromBar; n < toBar; ++n)
            {
                film.shot (c.bar (n) - Film::leadIn, 0.0, shotOf (false));
                film.shot (c.beat (4 * n + 1.5), 0.4, shotOf (true));
            }
        };

        /* ---- the hook: UNIT ONE raps the first line from the first frame ---- */
        film.cut (0.0, 135.0, [song] { setSound (song, "robot8", "UNIT ONE", "DRY", "NONE", "NONE"); });
        const Clock robot { 0.0, 135.0 };
        followLamp (robot, 0, 2, wordsShot);
        film.caption (0.0, 2.6, "SOUND ON", "Type lyrics. It raps them.", "Robot Vocal 0.2 for your DAW");

        /* ---- WORDS: new lines typed over the old, each in time for its bar on the next round ---- */
        film.shot (robot.bar (2) - Film::leadIn, 0.0, wordsShot (false));
        film.caption (2.6, 5.0, "WORDS", "Type your own lines");
        film.caption (5.0, robot.bar (4), "WORDS", "Each line fits the beat");
        film.caption (robot.bar (4), 9.8, "WORDS", "Next loop, it raps them");
        film.caption (9.8, robot.bar (7), "WORDS", "Change a line while it plays");
        film.showCursor (2.7, true);
        double t = 2.9;
        for (int i = 0; i < 4; ++i)
        {
            const auto old = firstLines[i];
            film.cursorTo (t - 0.25, 0.22, [&film, old] { return film.lyricsArea (old).getCentre(); });
            film.cursorTo (t + 0.25, 0.3, [&film, old] { return film.lyricsArea (old).getBottomRight().translated (24.0f, 14.0f); });
            const auto done = film.typeOver (t, 21.0, old, typedLines[i]);
            film.at (done, [] {}, true);
            check (done, robot.before (4 + i), "a typed line");
            t = done + 0.15;
        }

        /* ---- VOICE: a voice for every line of a round ---- */
        showPage (robot.bar (7) - 0.1, "VOICE");
        film.shot (robot.bar (7), 0.0, stack ({ lineDisplay, browser, firstSteps }));
        film.caption (robot.bar (7), 14.8, "VOICE", "Pick from 49 voices");
        film.caption (14.8, 17.2, "VOICE", "Click one for the next line");
        film.caption (17.2, robot.bar (11), "VOICE", "Old computer voices");
        const char* const voiceNames[] { "HOME MICRO", "DESKTOP", "ROBOSOFT", "UNIT ONE" };
        for (int k = 0; k < 4; ++k)
        {
            const auto v = voice (voiceNames[k]);
            const auto due = robot.before (8 + k);
            film.cursorTo (due - 1.45, 0.35, folderOf (film, voices, v.bank));
            film.press (due - 1.0, folderOf (film, voices, v.bank));
            film.cursorTo (due - 0.85, 0.3, itemOf (film, voices, v.id));
            film.press (due - 0.45, itemOf (film, voices, v.id), true);
        }

        /* ---- EFFECT: a vocoder, a delay with it, less of the vocoder, then the delay alone ---- */
        const auto& robots = rv::robotPresets::robots();
        const auto& spaces = rv::robotPresets::spaces();
        const auto brazen = effectItem ("ROBOT", robots, "BRAZEN HEAD II");
        const auto dry = effectItem ("ROBOT", robots, "DRY");
        const auto delay = effectItem ("SPACE", spaces, "DELAY 3/16");
        const auto effectCamera = showing (showing (browser, itemArea (film, effects, "ROBOT", brazen)), itemArea (film, effects, "SPACE", delay));
        showPage (robot.bar (11) - 0.1, "EFFECT");
        film.shot (robot.bar (11), 0.0, stack ({ lineDisplay, effectCamera, amounts }));
        film.caption (robot.bar (11), 21.9, "EFFECT", "Add a robot choir");
        film.caption (21.9, 24.2, "EFFECT", "Add an echo");
        film.caption (24.2, robot.bar (15), "EFFECT", "Turn the effect down");
        auto due = robot.before (12);
        film.cursorTo (due - 0.9, 0.35, itemOf (film, effects, brazen));
        film.press (due - 0.45, itemOf (film, effects, brazen), true);
        due = robot.before (13);
        film.cursorTo (due - 1.45, 0.35, folderOf (film, effects, "SPACE"));
        film.press (due - 1.0, folderOf (film, effects, "SPACE"));
        film.cursorTo (due - 0.85, 0.3, itemOf (film, effects, delay));
        film.press (due - 0.45, itemOf (film, effects, delay), true);
        due = robot.before (14);
        auto& mixDown = *film.arrows (robotMix).first;
        film.cursorTo (due - 1.6, 0.35, mixDown);
        for (int i = 0; i < 5; ++i)
            film.click (due - 1.15 + 0.18 * i, mixDown, i == 4);
        due = robot.before (15);
        film.cursorTo (due - 1.45, 0.35, folderOf (film, effects, "ROBOT"));
        film.press (due - 1.0, folderOf (film, effects, "ROBOT"));
        film.cursorTo (due - 0.85, 0.3, itemOf (film, effects, dry));
        film.press (due - 0.45, itemOf (film, effects, dry), true);

        /* ---- STEPS: the fourth line, "Robot vocal, rap some more", worked on the step row itself ---- */
        showPage (robot.bar (15) - 0.1, "STEPS");
        film.shot (robot.bar (15), 0.0, stepsShot (true));
        film.caption (robot.bar (15), 29.3, "STEPS", "Drag to make a word longer");
        film.caption (29.3, 31.2, "STEPS", "Scroll to change the note");
        film.caption (31.2, robot.bar (19), "STEPS", "Drag a step to move it");
        film.caption (robot.bar (19), robot.bar (20), "STEPS", "Hear it on the next loop");
        /* the row stays on the line being edited, the fourth */
        film.cursorTo (robot.bar (15) + 0.1, 0.4, follow);
        film.click (robot.bar (15) + 0.65, follow);
        /* "more" sounds to the end of the bar */
        film.cursorTo (27.85, 0.35, stepKey (film, 12, 0.93f));
        film.drag (28.3, 0.6, stepKey (film, 12, 0.93f), stepKey (film, 15, 0.8f), true);
        /* "rap" five semitones up */
        film.cursorTo (29.2, 0.35, stepKey (film, 8));
        film.wheel (29.7, stepKey (film, 8), 5, 0.12, true);
        film.shot (30.7, 0.45, stepsShot (false));
        /* "vo" a step later */
        film.cursorTo (31.0, 0.35, stepKey (film, 4));
        film.drag (31.6, 0.45, stepKey (film, 4), stepKey (film, 5), true);
        check (32.4, robot.before (19), "the step edits");
        followLamp (robot, 19, 20, stepsShot);
        /* the row follows what plays again */
        film.cursorTo (robot.beat (77.0), 0.35, follow);
        film.click (robot.beat (77.9), follow);
        film.showCursor (robot.beat (79.0), false);

        /* ---- MIDI: the clip dragged out, then a fifth line: the clip needs a note more, DRAG AGAIN ---- */
        showPage (robot.bar (20) - 0.1, "WORDS");
        const auto midiShot = stack ({ mainKeys, keyList, lyrics });
        film.shot (robot.bar (20), 0.0, midiShot);
        film.caption (robot.bar (20), 37.5, "MIDI", "Drag the clip into your DAW");
        film.caption (37.5, 39.3, "MIDI", "Each line has its own note");
        film.caption (39.3, robot.bar (24), "MIDI", "Add a line? Drag it again.");
        film.showCursor (robot.bar (20) + 0.05, true);
        film.cursorTo (robot.bar (20) + 0.1, 0.3, dragKey);
        film.at (35.95, [&dragKey] { dragKey.setState (juce::Button::buttonDown); });
        film.carryClip (36.0, 37.2);
        /* out of the frame on the right, as if into the DAW */
        film.cursorTo (36.05, 1.1, [] { return juce::Point<float> (420.0f, 120.0f); });
        film.at (37.2, [&dragKey, &film, song] () mutable {
            dragKey.setState (juce::Button::buttonNormal);
            song.setProperty (ids::draggedClip, liveClip::signature (*film.plugin().score(), song[ids::baseKey]), nullptr);
        });
        film.showCursor (37.2, false);
        film.showCursor (39.3, true);
        film.cursorTo (39.32, 0.25, [&film] { return film.lyricsArea ({}).getCentre(); });
        film.cursorTo (39.85, 0.3, [&film] { return film.lyricsArea ({}).getBottomRight().translated (40.0f, 30.0f); });
        const auto added = film.typeOver (39.6, 21.0, {}, juce::String ("\n") + addedLine);
        film.at (added, [] {}, true);
        check (added, robot.before (24), "the fifth line");
        film.showCursor (added + 0.1, false);

        /* ---- FLOW: the flows by tempo, then three of them at their tempos ---- */
        showPage (robot.bar (24) - 0.1, "FLOW");
        film.shot (robot.bar (24), 0.0, stack ({ tempo, lineDisplay, flowBrowser }));
        film.caption (robot.bar (24), robot.bar (25), "FLOW", "17 flows, sorted by tempo", "The tempo comes from your DAW");
        film.cursorTo (robot.bar (24) + 0.1, 0.35, folderOf (film, flows, "UNDER 100 BPM"));
        film.press (robot.bar (24) + 0.6, folderOf (film, flows, "UNDER 100 BPM"));
        film.cursorTo (robot.bar (24) + 0.8, 0.3, itemOf (film, flows, "boombap"));
        film.press (robot.bar (24) + 1.2, itemOf (film, flows, "boombap"), true);
        film.showCursor (robot.bar (25) - 0.3, false);

        struct Tempo
        {
            double bpm;
            const char* flow;
            const char* title;
            int bars;
            const char* voice;
            const char* robot;
            const char* space;
            const char* lyrics;
        };
        const Tempo tempos[] {
            { 90.0, "boombap", "Boom bap at 90 BPM", 1, "DESKTOP", "DRY", "ECHO THROW", boomBapLine },
            { 112.0, "couplet", "Old school at 112 BPM", 1, "HOME MICRO", "TIGHT DELAY", "NONE", oldSchoolLine },
            { 150.0, "halftime", "Half-time trap at 150 BPM", 2, "ROBOSOFT", "DRY", "REVERSE SWELL", halfTimeLines },
        };
        auto cutAt = robot.bar (25) - Film::leadIn;
        for (const auto& tempoPart : tempos)
        {
            film.cut (cutAt, tempoPart.bpm, [song, tempoPart] () mutable {
                setSound (song, tempoPart.flow, tempoPart.voice, tempoPart.robot, "NONE", tempoPart.space);
                song.setProperty (ids::lyrics, juce::String (tempoPart.lyrics), nullptr);
            });
            const Clock clock { Film::frameTime (cutAt), tempoPart.bpm };
            const auto next = clock.bar (tempoPart.bars) - Film::leadIn;
            film.caption (clock.start, next, "FLOW", tempoPart.title);
            cutAt = next;
        }

        /* ---- the end: the last two lines at 135 as on the first frame, leading back into it ---- */
        film.cut (cutAt, 135.0, [song] () mutable {
            setSound (song, "robot8", "UNIT ONE", "DRY", "NONE", "NONE");
            song.setProperty (ids::lyrics, typedLyrics(), nullptr);
        }, 3);
        showPage (cutAt, "WORDS");
        const Clock last { Film::frameTime (cutAt), 135.0 };
        followLamp (last, 0, 2, wordsShot);
        film.endCard (last.start);
        return last.bar (2) - Film::leadIn;
    }
}
