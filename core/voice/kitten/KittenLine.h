#pragma once

#include "render/TimingPlanner.h"
#include "voice/chip/Chip.h"

#include <cstdint>
#include <vector>

/*
 * A song's lines as Kitten says them, placed on the beat in 10 ms frames: the
 * work SPELLER II and the HUMANOID voices share. Kitten speaks every line in
 * one go, the speech is analysed in 10 ms frames, and the frames are moved
 * onto the beat syllable by syllable: the onset runs up to the vowel, the
 * vowel starts on the step and holds, a final stop gets a closure and a burst,
 * and the voice rings on a moment into a rest. Tuned by ear and with speech
 * recognisers on a prototype (December 2026, round 11).
 */
namespace rv::kitten
{
    /** A frame on the song's timeline as the chip speaks it, and where in Kitten's speech it came from. */
    struct Placed : chip::Frame
    {
        /** The line it came from (-1 for a rest) and its 10 ms frame in that line's speech. */
        int line = -1, source = -1;
        /** Its energy as the speech had it, so what the placing changed can be followed without the chip. */
        int was = 0;
        /** Its pitch on the song's note before the chip's table of periods rounded it, and that note; 0 when unvoiced. */
        double target = 0.0, note = 0.0;
        /** Part of a vowel, which holds its loudness until its last 20 ms. */
        bool vowel = false;
    };

    /** One line of Kitten's speech at 24 kHz, levelled, with its voicing and pitch per 10 ms frame. */
    struct LineSpeech
    {
        std::vector<float> samples;
        std::vector<bool> voiced;
        std::vector<double> hz;
    };

    struct PlacedSong
    {
        /** The song frame the frames' times count from. */
        std::int64_t origin = 0;
        /** In time order, the gaps between them filled with rests. */
        std::vector<Placed> frames;
        std::vector<LineSpeech> lines;
    };

    /** Speaks the lines of [phones] in Kitten's [speaker] and places them on the beat; empty without Kitten. */
    PlacedSong place (const TimedPhones& phones, double sampleRate, int speaker);
}
