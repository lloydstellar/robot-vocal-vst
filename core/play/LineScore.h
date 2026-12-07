#pragma once

#include "dsp/Effect.h"
#include "render/TimingPlanner.h"
#include "score/Song.h"
#include "voice/VoiceEngine.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace rv
{
    /** A syllable of a rendered line: its text and where it sounds, in frames from the line's bar line. */
    struct TakeSyllable
    {
        std::string text;
        int slot = 0;
        int length = 1;
        bool stressed = false;
        std::int64_t start = 0;
        std::int64_t vowelStart = 0;
        std::int64_t end = 0;
        /** Its index among the syllables of the line. */
        int syllable = 0;
        /** Before a comma or a full stop, or the last of the line: it may sound a step longer. */
        bool phraseEnd = false;
    };

    /**
     * One line rendered on its own, at the tempo and rate of the host, ready to
     * play from its bar line. Frames count from that bar line: a pickup and the
     * consonants before the first beat sit at negative frames.
     */
    struct LineTake
    {
        int bars = 1;
        int slotsPerBar = 16;
        /** Slots of the pickup before the bar line: 0 when the line starts on the one. */
        int pickupSlots = 0;
        /** Frame of sample 0 of [channels]. */
        std::int64_t origin = 0;
        /** Where the first sound starts, and where the voice (not its echoes) stops. */
        std::int64_t firstSound = 0;
        std::int64_t voiceEnd = 0;
        Channels channels;
        std::vector<TakeSyllable> syllables;
        /** For a line that follows this one in its block: whether it keeps its pickup. */
        bool nextKeepsPickup = true;
        /** The share of its steps a syllable sounds. */
        double gate = 0.85;
        float peak = 0.0f;

        std::int64_t length() const { return channels.empty() ? 0 : static_cast<std::int64_t> (channels[0].size()); }
        std::int64_t end() const { return origin + length(); }
    };

    /** A line of the lyrics: its text, its block (lines between blank lines) and its takes. */
    struct ScoreLine
    {
        std::string text;
        int block = 0;
        /** The next line of the same block, or -1 at the end of a block. */
        int next = -1;
        /** With its pickup, and on the bar line; the same take when the line has no pickup. */
        std::shared_ptr<const LineTake> withPickup;
        std::shared_ptr<const LineTake> onBar;
    };

    /** A line of the song as a note of its MIDI clip, in quarter notes from the clip's start. */
    struct SongNote
    {
        int line = 0;
        double start = 0.0, end = 0.0;
    };

    /** The whole lyrics as lines that MIDI notes start, rendered for one tempo and sample rate. */
    struct LineScore
    {
        double bpm = 120.0;
        double sampleRate = 48'000.0;
        std::vector<ScoreLine> lines;
        /** One gain for every take, so the loudest peak of the song is at 0.8. */
        float gain = 1.0f;
        std::uint64_t generation = 0;
        /**
         * The song as the notes of its MIDI clip, for the plugin's own preview:
         * the notes before [loopStart] play once, the others every time round,
         * up to [loopEnd]. Filled in by the plugin before the score is played.
         */
        std::vector<SongNote> songNotes;
        double loopStart = 0.0, loopEnd = 0.0;
        /** Whether lines may start before their bar line; without, every take starts on it. */
        bool pickups = true;

        const ScoreLine* line (int index) const
        {
            return index >= 0 && index < static_cast<int> (lines.size()) ? &lines[static_cast<std::size_t> (index)] : nullptr;
        }
    };

    /** What decides the sound of a song in the plugin; the tempo and rate come from the host. */
    struct ScoreRequest
    {
        Song song;
        /** The lyrics as typed: one line per line, blank lines between blocks. */
        std::string lyrics;
        double bpm = 120.0;
        double sampleRate = 48'000.0;
        /** Whether a line may start a few steps before its bar line, as a rapper does; without, every line starts on it. */
        bool pickups = true;
        /** Every line in one bar, however many syllables it has; without, the flow gives a line the bars it needs (up to four). */
        bool oneBarLines = false;
        /** Whether the repeats of a stutter end where the next syllable starts; without, they run on as long as their notes. */
        bool stuttersFit = false;
    };

    /** The lines of [lyrics] that are not blank, with the block each one is in. */
    struct LyricLines
    {
        std::vector<std::string> texts;
        std::vector<int> blocks;
    };

    LyricLines splitIntoLines (const std::string& lyrics);

    /**
     * Renders every line of the lyrics on its own, twice when it has a pickup:
     * once with it, for a note that starts early enough, and once starting on the
     * bar line. Without pickups (ScoreRequest::pickups) every line has the one
     * take on its bar line. A line that follows the line before in its block makes way for it
     * as in the app: its last word ends 10 ms before the next line's first sound.
     */
    class LineRenderer
    {
    public:
        LineRenderer (std::shared_ptr<const Lyrics> lyrics, std::shared_ptr<const VoiceRegistry> voices);

        /** Renders the score; [cancelled] is checked between lines and stops the render early (returns null). */
        std::shared_ptr<LineScore> render (const ScoreRequest& request, const std::function<bool()>& cancelled = {}) const;

    private:
        std::shared_ptr<const Lyrics> lyrics;
        std::shared_ptr<const VoiceRegistry> voices;
    };
}
