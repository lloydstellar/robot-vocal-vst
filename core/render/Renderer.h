#pragma once

#include "dsp/Effect.h"
#include "render/TimingPlanner.h"
#include "score/Song.h"
#include "voice/VoiceEngine.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace rv
{
    /** A line of the song with its syllables, where they go and the bar it starts in. */
    struct ArrangedLine
    {
        int index = 0;
        LyricLine lyric;
        std::vector<Syllable> syllables;
        const FlowPreset* preset = nullptr;
        LinePlacement placement;
        int startBar = 0;

        int startTick() const { return startBar * ticks::bar; }
    };

    /** The whole song on the grid: the lines one after the other, each in its own whole bars. */
    struct Arrangement
    {
        std::vector<ArrangedLine> lines;
        int bars = 1;
    };

    namespace arranger
    {
        Arrangement arrange (const Song& song, const Lyrics& lyrics);
    }

    /**
     * The rendered vocal: one channel (mono) or two (stereo, when a stereo effect
     * is on), from song frame [origin] on (negative when a pickup, a consonant or a
     * reverse swell starts before bar 1). The song itself is exactly [loopFrames]
     * long, a whole number of bars.
     */
    struct VocalTake
    {
        Channels channels;
        /** The voice before every effect, mono, the same length and origin: the dry stem. */
        std::vector<float> dry;
        std::int64_t origin = 0;
        std::int64_t loopFrames = 0;
        double bpm = 120.0;
        int bars = 1;
        TimedPhones phones;

        bool stereo() const { return channels.size() == 2; }
    };

    namespace renderer
    {
        constexpr float peakLevel = 0.8f;

        VocalTake render (const Song& song, const Arrangement& arrangement, const VoiceEngine& engine, double sampleRate);

        /** The frequency of a MIDI note. */
        double hz (double midi);

        /** The planned pitch at a song frame: the phone sounding there, else the one before. */
        double pitchAt (const TimedPhones& phones, std::int64_t frame);

        /** How much of the voice is noise at a song frame, for the carrier of a vocoder or talkbox. */
        std::function<double (std::int64_t)> noiseTrack (const TimedPhones& phones, double rate);

        /** The first and last frame of every syllable that [pick] selects. */
        std::vector<FrameRange> syllableRanges (const TimedPhones& phones, bool lineEnds);

        /**
         * Stutters: the start of a syllable repeated [repeats] times in 32nds (16ths
         * for two), "ro-ro-ro-robot", after which the syllable goes on where the
         * time has got to. Short fades keep the cuts from clicking. With
         * [beforeNext] the repeats end where the next syllable starts, each one
         * shorter when they would run into it.
         */
        void stutter (std::vector<float>& x, std::int64_t origin, const TimedPhones& phones, const std::vector<std::pair<int, int>>& stutters, double bpm, double rate,
            bool beforeNext = false);

        /**
         * The robot, the movement and the room of [song] on [voice], each as much
         * as the song asks (Song::robotMix and the rest): the robot mixed with the
         * voice brought to its level, the movement with what went into it, the
         * room's share scaled and its decay stretched. At 1 each is the preset.
         */
        Channels effects (Channels voice, const FxContext& ctx, const Song& song);

        /** Scales all [channels] together so their highest peak is [peakLevel]. */
        void normalise (std::vector<std::vector<float>*> channels);

        /**
         * The take as a loop of exactly [VocalTake::loopFrames] frames: what rings
         * past the end is added to the start, and what starts before bar 1 is added
         * to the end. Looped, every vowel stays on its beat.
         */
        Channels loop (const VocalTake& take, bool dry = false);

        /** The take as a loop and as it sounds played once, both with one gain. */
        std::pair<Channels, Channels> preview (const VocalTake& take);
    }
}
