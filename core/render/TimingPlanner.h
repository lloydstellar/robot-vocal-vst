#pragma once

#include "score/FlowPlacer.h"
#include "text/Lyrics.h"

#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <vector>

namespace rv
{
    /** One phoneme with its place in the song, in frames from the downbeat of bar 1. */
    struct TimedPhone
    {
        Ph ph = Ph::AH;
        std::int64_t start = 0;
        std::int64_t end = 0;
        bool stressed = false;
        double pitchHz = 130.0;
        /** The syllable and the word in the whole song, counted from 0. */
        int syllable = 0;
        int word = 0;
        /** Part of the last syllable of its line: where an echo throw goes. */
        bool lineEnd = false;
        /** Part of the first syllable of its line: where a reverse swell leads in. */
        bool lineStart = false;
        bool vowel = false;
        /** The song's key (rv::scale), 0 for none: a voice that sings a melody of its own keeps it in the key. */
        int key = 0;
    };

    using TimedPhones = std::vector<TimedPhone>;

    constexpr std::int64_t noFrame = std::numeric_limits<std::int64_t>::min();
    constexpr std::int64_t endOfTime = std::numeric_limits<std::int64_t>::max();

    /**
     * Turns placed syllables into phonemes with exact start and end frames.
     *
     * The point of a syllable that a listener hears as "on the beat" is close to
     * the onset of its vowel (the perceptual centre; docs/research/04, section 2).
     * Robot voices, whose consonants are soft next to their vowels, are heard at
     * the vowel itself. So the vowel starts at `beat + lead` with
     * `lead = min(feel x onset length, 60 ms)`, feel 0 by default (the vowel on
     * the step), and the onset consonants run up to it before the beat. A run-up
     * longer than half of the previous syllable's time, or a vowel squeezed by
     * its coda, is compressed towards Klatt's minimum durations (the auto-fit rule
     * of OpenUtau).
     *
     * Where one line meets the next, the next line goes first: a pickup into it
     * ("the", "a") keeps its consonants, and the last word of this line ends
     * 10 ms before them, as a rapper cuts a held word short for the next line.
     */
    class TimingPlanner
    {
    public:
        struct Settings
        {
            double bpm = 120.0;
            double swing = 0.5;
            double offsetMs = 0.0;
            double gate = 0.85;
            double feel = 0.0;
            /** Steps a syllable sounds (syllable index to steps), instead of [gate]; never past the next syllable. */
            std::map<int, int> holds;
        };

        explicit TimingPlanner (double sampleRate) : rate (sampleRate) {}

        /**
         * The most steps a syllable sounds unless set by hand: two, and three at
         * the end of a phrase (before a comma or a full stop, or the end of the
         * line), so no word is drawn out however much room the flow leaves.
         */
        static int longestSteps (bool phraseEnd) { return phraseEnd ? 3 : 2; }

        /**
         * [lineBeforeEnds] is where the line before ends and [nextLineStarts] where
         * the line after starts on its own: lines do not overlap.
         */
        TimedPhones plan (const std::vector<Syllable>& syllables,
            const LinePlacement& placement,
            int lineStartTick,
            const Settings& settings,
            int syllableBase,
            int wordBase,
            std::int64_t lineBeforeEnds,
            std::int64_t nextLineStarts,
            const std::function<double (int syllable)>& pitchOf) const;

    private:
        std::vector<std::int64_t> beats (const LinePlacement& placement, int lineStartTick, const Settings& settings) const;
        std::int64_t lead (std::int64_t onsetFrames, double feel) const;
        std::vector<std::int64_t> compress (const std::vector<Ph>& phs, const std::vector<std::int64_t>& lengths, std::int64_t target) const;
        std::int64_t ms (double milliseconds) const;

        double rate;
    };

    /**
     * Inherent and minimum phoneme durations in milliseconds, after the values of
     * Klatt's duration rules (1979), rounded. Unstressed vowels are shorter.
     */
    namespace durations
    {
        double inherent (Ph ph, bool stressed);
        double minimum (Ph ph);
    }
}
