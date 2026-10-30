#include "Script.h"

#include "dsp/Effect.h"
#include "ui/FlowMenu.h"
#include "voice/VoiceEngine.h"

namespace script
{
    namespace
    {
        namespace ids = songState::ids;
        using Place = Film::Place;

        /** The whole panel, with the captions in a column at its left. */
        const Film::Shot full { { 440.0f, 70.0f, 1424.0f, 940.0f }, { 0.0f, 0.0f, 1000.0f, 660.0f } };

        /** The displays, the main keys and the step row across the frame, with the captions under them. */
        const Film::Shot top { { 48.0f, 150.0f, 1824.0f, 1824.0f * 0.282f }, { 0.0f, 16.0f, 1000.0f, 282.0f } };

        /**
         * Heard time at a tempo. Beat 0 is the bar line of the first line: PREVIEW
         * starts a beat before it, and the plugin is heard a latency after it plays.
         * A line's note comes a beat before its bar line, and takes the score
         * rendered by then: a change for the line on beat B must be rendered by
         * beat B - 1.34 (at 135 BPM).
         */
        struct Clock
        {
            double start = 0.0, bpm = 135.0;
            double beat (double b) const { return start + (b + 1.0) * 60.0 / bpm + PluginProcessor::latencySeconds; }
        };

        std::string voiceId (const juce::String& name)
        {
            for (const auto& v : rv::VoiceRegistry::standard()->all())
                if (name == juce::String (v.name))
                    return v.id;
            jassertfalse;
            return {};
        }

        std::string presetId (const std::vector<rv::RobotPreset>& list, const juce::String& name)
        {
            for (const auto& p : list)
                if (name == juce::String (p.name))
                    return p.id;
            jassertfalse;
            return {};
        }

        int indexOf (const std::vector<rv::RobotPreset>& list, const juce::String& name)
        {
            for (std::size_t i = 0; i < list.size(); ++i)
                if (name == juce::String (list[i].name))
                    return static_cast<int> (i);
            jassertfalse;
            return 0;
        }

        /**
         * Steps a selector from one preset to another with its arrow keys, the short
         * way round (the list wraps), one click per step; the last click lands on [last].
         */
        void stepTo (Film& film, Selector& s, const std::vector<rv::RobotPreset>& list, const juce::String& from, const juce::String& to, double last)
        {
            const int n = static_cast<int> (list.size());
            const int a = indexOf (list, from), b = indexOf (list, to);
            const int forward = (b - a + n) % n, backward = (a - b + n) % n;
            const auto [back, next] = film.arrows (s);
            auto* arrow = forward <= backward ? next : back;
            const int clicks = juce::jmin (forward, backward);
            const double spacing = 0.2;
            const double first = last - spacing * (clicks - 1);
            film.cursorTo (first - 0.45, 0.35, *arrow);
            for (int i = 0; i < clicks; ++i)
                film.click (first + spacing * i, *arrow, i == clicks - 1);
        }

        /** The middle of a key on the step row: 0 to 3 the pickup, then the 16 steps of the bar (StepRow::keyArea). */
        Film::Target stepKey (Film& film, int index)
        {
            return [&film, index] {
                auto* row = film.all<StepRow>().front();
                auto area = film.areaOf (*row).reduced (3.0f, 0.0f);
                constexpr int keys = 20;
                const float keyWidth = (area.getWidth() - 18.0f - 6.0f * (keys - 2)) / keys;
                area.removeFromTop (22.0f);
                const float x = area.getX() + static_cast<float> (index) * (keyWidth + 6.0f) + (index >= 4 ? 12.0f : 0.0f);
                return juce::Point<float> { x + keyWidth / 2.0f, area.getY() + 30.0f };
            };
        }

        /** Sets the song for a part of the film: flow, voice and effects. */
        void setSong (juce::ValueTree song, const char* flow, const char* voice, const char* robot, const char* motion, const char* space)
        {
            songState::clearPlacements (song);
            song.setProperty (ids::flow, flow, nullptr);
            song.setProperty (ids::voice, juce::String (voiceId (voice)), nullptr);
            song.setProperty (ids::effect, juce::String (presetId (rv::robotPresets::robots(), robot)), nullptr);
            song.setProperty (ids::motion, juce::String (presetId (rv::robotPresets::motions(), motion)), nullptr);
            song.setProperty (ids::space, juce::String (presetId (rv::robotPresets::spaces(), space)), nullptr);
        }
    }

    std::vector<std::pair<double, std::string>> flowsAndTempos()
    {
        return { { 135.0, "robot8" }, { 90.0, "boombap" }, { 112.0, "couplet" }, { 150.0, "halftime" } };
    }

    double write (Film& film)
    {
        auto& plugin = film.plugin();
        auto song = plugin.song();
        auto& previewKey = *film.key ("PREVIEW");
        auto& wordsKey = *film.key ("WORDS");
        auto& voiceKey = *film.key ("VOICE");
        auto& effectKey = *film.key ("EFFECT");
        auto& outKey = *film.key ("OUT");
        auto& page = *film.all<EffectPage>().front();
        auto& robot = *film.selector ("The robot", &page);
        auto& motion = *film.selector ("Movement after", &page);
        auto& space = *film.selector ("Room around", &page);

        /* ---- typing the lyrics, then PREVIEW at 135 BPM ---- */
        film.shot (0.0, 0.0, full);
        film.cut (0.0, 135.0, [song] () mutable {
            setSong (song, "robot8", "UNIT ONE", "DRY", "NONE", "NONE");
            song.setProperty (ids::lyrics, juce::String(), nullptr);
        }, false);
        const auto typed = film.type (0.4, 48.0, songState::defaultLyrics());
        film.at (typed, [] {}, true);
        film.showCursor (typed + 0.05, true);
        film.cursorTo (typed + 0.1, 0.5, previewKey);
        const auto press = typed + 0.75;
        film.click (press, previewKey);
        const Clock robot8 { Film::frameTime (press + 0.12), 135.0 };
        const auto b = [&robot8] (double beat) { return robot8.beat (beat); };

        film.caption (0.0, robot8.start - 0.1, Place::column, "VST3 INSTRUMENT", "ROBOT VOCAL", "Type your lyrics, one rap line per line.");
        film.showCursor (robot8.start + 0.5, false);
        film.shot (robot8.start + 0.1, 0.8, top);
        film.caption (robot8.start + 0.6, b (3.9), Place::band, "135 BPM", "PREVIEW",
            "Press PREVIEW to hear your lyrics on an example beat, at the tempo of your set.");
        film.caption (b (4.0), b (10.4), Place::band, "135 BPM", "ROBOT 8THS",
            "One of 17 flows: a syllable on every 8th note, flat and even. Each sits on a step of the bar.");

        /* ---- four voices, one per line ---- */
        film.shot (b (10.0), 0.8, full);
        film.showCursor (b (10.4), true);
        film.cursorTo (b (10.4), 0.45, voiceKey);
        film.click (b (11.2), voiceKey);
        film.caption (b (11.0), b (27.4), Place::column, "VOICE", "49 VOICES", "Six banks: formant, 8-bit, Whackintalk, Flite, LPC chip and eSpeak NG.");
        const std::pair<const char*, const char*> voices[] { { "8-BIT", "HOME MICRO" }, { "WHACKINTALK", "DESKTOP" }, { "ESPEAK NG", "ROBOSOFT" }, { "FORMANT", "UNIT ONE" } };
        for (int k = 0; k < 4; ++k)
        {
            const double bar = 16.0 + 4.0 * k;
            auto& bank = *film.key (voices[k].first);
            auto& voice = *film.key (voices[k].second);
            film.cursorTo (b (bar - 4.0), 0.3, bank);
            film.click (b (bar - 3.3), bank);
            film.cursorTo (b (bar - 2.9), 0.3, voice);
            film.click (b (bar - 2.4), voice, true);
        }

        /* ---- effects, one or two at a time: a vocoder choir, a delay, then a chorus instead of the vocoder ---- */
        film.cursorTo (b (26.9), 0.4, effectKey);
        film.click (b (27.6), effectKey);
        film.caption (b (27.8), b (43.6), Place::column, "EFFECT", "ROBOT, MOTION, SPACE",
            "A vocoder on a choir first, then a dotted 8th delay with a wide chorus.");
        const auto& robots = rv::robotPresets::robots();
        const auto& motions = rv::robotPresets::motions();
        const auto& spaces = rv::robotPresets::spaces();
        stepTo (film, robot, robots, "DRY", "BRAZEN HEAD II", b (29.6));
        stepTo (film, space, spaces, "NONE", "DELAY 3/16", b (33.6));
        stepTo (film, robot, robots, "BRAZEN HEAD II", "DRY", b (37.6));
        stepTo (film, motion, motions, "NONE", "WIDE CHORUS", b (41.6));

        /* ---- STEPS: "Ro" of the fourth line stutters the next time round ---- */
        film.cursorTo (b (43.4), 0.45, stepKey (film, 4));
        film.clickAt (b (44.5), stepKey (film, 4), [&film] { film.all<StepRow>().front()->onStep (0, false); });
        film.caption (b (44.8), b (51.6), Place::column, "STEPS", "STUTTER",
            "Click a syllable to move it, stretch it, give it a note or stutter it: ro-ro-ro-robot.");
        auto& stutter = *film.key ("STUTTER");
        film.cursorTo (b (45.1), 0.35, stutter);
        film.click (b (45.9), stutter);
        film.click (b (46.5), stutter, true);
        film.showCursor (b (50.5), false);
        film.shot (b (51.4), 0.8, top);
        film.caption (b (52.2), b (63.8), Place::band, "STEPS", "STUTTER",
            "Click a syllable to move it, stretch it, give it a note or stutter it: ro-ro-ro-robot.");

        /* ---- other tempos and flows, as cuts ---- */
        struct Tempo
        {
            double bpm;
            const char* flow;
            const char* title;
            const char* body;
            double beats;
            const char* voice;
            const char* robot;
            const char* space;
        };
        const Tempo tempos[] {
            { 90.0, "boombap", "BOOM BAP LAID BACK", "Dense, with swing, a little behind the beat. Here the last word of a line echoes.", 8.0, "DESKTOP", "DRY", "ECHO THROW" },
            { 112.0, "couplet", "OLD-SCHOOL COUPLET", "Even lines with the rhyme on beat 4, the way early rap did it.", 8.0, "HOME MICRO", "TIGHT DELAY", "NONE" },
            { 150.0, "halftime", "HALF-TIME TRAP", "A half-time feel over two bars. The tempo always comes from your DAW.", 12.0, "ROBOSOFT", "DRY", "REVERSE SWELL" },
        };
        auto cutAt = Film::frameTime (b (64.0) - 0.06);
        for (const auto& t : tempos)
        {
            film.cut (cutAt, t.bpm, [song, t] {
                setSong (song, t.flow, t.voice, t.robot, "NONE", t.space);
            });
            const Clock clock { cutAt, t.bpm };
            const auto next = Film::frameTime (clock.beat (t.beats) - 0.06);
            film.caption (cutAt + 0.1, next - 0.05, Place::band, juce::String (static_cast<int> (t.bpm)) + " BPM", t.title, t.body);
            cutAt = next;
        }

        /* ---- back at 135: the MIDI clip and the audio out ---- */
        film.cut (cutAt, 135.0, [song] () mutable {
            setSong (song, "robot8", "UNIT ONE", "DRY", "ENSEMBLE", "DELAY 3/16");
            /* the fourth line without its stutter again */
            auto edits = songState::lineEdits (song, 3);
            edits.stutters.clear();
            songState::setLineEdits (song, 3, edits);
        });
        film.shot (cutAt, 0.0, full);
        const Clock last { cutAt, 135.0 };
        const auto l = [&last] (double beat) { return last.beat (beat); };
        film.showCursor (cutAt + 0.1, true);
        film.cursorTo (cutAt + 0.1, 0.45, wordsKey);
        film.click (l (0.6), wordsKey);
        film.caption (cutAt + 0.2, l (7.8), Place::column, "135 BPM", "ONE NOTE PER LINE",
            "Drag the MIDI clip into your DAW. Line 1 plays on C1, line 2 on C#1, and so on.");
        film.cursorTo (l (2.2), 0.6, *film.key ("DRAG MIDI CLIP"));
        film.cursorTo (l (7.0), 0.4, outKey);
        film.click (l (7.8), outKey);
        film.cursorTo (l (8.4), 0.45, *film.key ("DRAG AUDIO"));
        film.caption (l (8.2), l (15.4), Place::column, "OUT", "DRAG AUDIO", "Or drag the vocal out as a WAV file at the tempo of your set.");

        /* ---- the end card over the next round ---- */
        film.showCursor (l (15.0), false);
        film.endCard (l (15.6));
        film.fadeOut (l (20.0), 3.0);
        return l (20.0) + 3.2;
    }
}
