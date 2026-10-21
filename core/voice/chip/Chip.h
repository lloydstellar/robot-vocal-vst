#pragma once

#include "voice/VoiceEngine.h"

#include <array>
#include <memory>
#include <vector>

/*
 * The speech chip of the 1978 talking spelling toy: the TMS5100 (TMC0281),
 * its tables and its synthesis after MAME's tms5110.cpp and tms5110r.hxx
 * (BSD-3-Clause, see licenses/BSD3-mame-tms5110.txt), as the Android app
 * ported them, with an encoder of our own. No word data of the chip is used.
 */
namespace rv::chip
{
    /** The chip's own rate: 8 kHz, a frame every 25 ms. */
    constexpr int rate = 8000;

    /**
     * The tables of one chip of the TMS5100 family: the loudness of each of the
     * 16 energy codes, the ten reflection coefficients each code stands for
     * (times 512), and the chirp that voiced frames start every period with.
     */
    struct Tables
    {
        std::array<int, 16> energy;
        std::array<std::vector<int>, 10> k;
        std::vector<int> chirp;

        /** The TMS5100 of the 1978 Speak & Spell, from MAME, which takes them from US patent 4,209,836 and the chip. */
        static const Tables& tms5100();
    };

    /** One stretch of speech for the chip: energy and ten coefficients as table indices, voiced or not, in output samples. */
    struct Frame
    {
        double start = 0.0, end = 0.0;
        int energy = 0;
        std::array<int, 10> k {};
        bool voiced = false;
        double hz = 100.0;
    };

    /** A frame to encode: from [start] to [end], analysed in a window of [width] around [at]. */
    struct Span
    {
        double start = 0.0, end = 0.0, at = 0.0, width = 0.0;
        bool voiced = false;
        double hz = 100.0;
        bool silent = false;
    };

    /**
     * Turns speech into frames for the chip, the way talking toys were made from
     * recordings: per frame a ten-pole LPC analysis at 8 kHz, every coefficient
     * rounded to the nearest one the chip knows, and the loudness to the energy
     * code that makes the chip about as loud as the speech. Voicing and pitch
     * come from the phonemes.
     */
    std::vector<Frame> encode (const std::vector<float>& speech, double scale, const std::vector<Span>& spans, const Tables& tables);

    /** Speaks [frames] into [length] samples at [sampleRate], the chip sample by sample. */
    std::vector<float> speak (const std::vector<Frame>& frames, int length, double sampleRate, const Tables& tables, int seed);
}

namespace rv
{
    /**
     * The talking spelling toy of 1978 as a voice: speech from another engine
     * (Flite's kal, a recorded male voice like the toy's), encoded into frames
     * for the TMS5100 the way its words were, and spoken by the chip.
     */
    class SpellEngine : public VoiceEngine
    {
    public:
        SpellEngine (std::shared_ptr<const VoiceEngine> source, std::string sourceVoice);
        std::string id() const override { return "chip"; }
        const std::vector<VoiceInfo>& voices() const override { return list; }
        Rendered render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const override;

        /** The chip's frames for [phones]: pieces of at most 25 ms that follow the phonemes, rests silent. */
        static std::vector<chip::Span> spans (const TimedPhones& phones, std::int64_t origin, double sampleRate, int length);

    private:
        std::shared_ptr<const VoiceEngine> source;
        std::string sourceVoice;
        std::vector<VoiceInfo> list;
    };
}
