#pragma once

#include "voice/VoiceEngine.h"

#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

/*
 * The retro voices: the synthesizer, phoneme table and voices of whackintalk
 * (https://github.com/joehahndev/whackintalk, Copyright (c) 2026 Joe Hahn, MIT
 * License, see licenses/MIT-whackintalk.txt), as the Android app ported them,
 * driven by the grid's timing instead of their own. The home computer voices
 * share the phonemes and timing and speak them with three tones.
 */
namespace rv::retro
{
    /** The rate the synthesizers run at, as the original does. */
    constexpr int rate = 22'050;

    /*
     * The control frame: one snapshot of every setting of the synthesizer, an
     * array indexed by these constants. Amplitudes are in dB the way Klatt wrote
     * them: 0 or less is off, 60 is unity.
     */
    namespace k
    {
        constexpr int F0 = 0, AV = 1, AH = 2, AF = 3;
        constexpr int F1 = 4, F2 = 5, F3 = 6, F4 = 7, F5 = 8;
        constexpr int B1 = 9, B2 = 10, B3 = 11, B4 = 12, B5 = 13;
        constexpr int FNP = 14, BNP = 15, FNZ = 16, BNZ = 17;
        constexpr int A2 = 18, A3 = 19, A4 = 20, A5 = 21, A6 = 22, AB = 23;
        constexpr int OQ = 24, TILT = 25;
        constexpr int size = 26;

        /** Loudness settings, which glide much faster than the formants. */
        constexpr std::array<int, 9> amplitudes { AV, AH, AF, A2, A3, A4, A5, A6, AB };
    }

    using Frame = std::array<double, k::size>;

    /** A neutral, schwa-like frame; every phoneme target overrides part of it. */
    const Frame& defaultFrame();

    /** Moves [out] from [a] towards [b]: formants by [spectral], loudness by [amplitude], both 0..1. */
    void blend (const Frame& a, const Frame& b, double spectral, double amplitude, Frame& out);

    /** Klatt's dB: 0 or less is silence, 60 is unity gain. */
    inline double linear (double db) { return db <= 0 ? 0.0 : std::pow (10.0, (db - 60) / 20); }

    /** Part of a frame: the settings a phoneme cares about, NaN for the rest. */
    struct Partial
    {
        std::array<double, k::size> values;

        Partial() { values.fill (std::numeric_limits<double>::quiet_NaN()); }

        /** This partial with every setting of [over] on top. */
        Partial operator+ (const Partial& over) const;
        double operator[] (int i) const { return values[static_cast<std::size_t> (i)]; }
        Partial& set (int i, double v)
        {
            values[static_cast<std::size_t> (i)] = v;
            return *this;
        }
    };

    enum class Kind { vowel, diphthong, nasal, liquid, glide, stop, affricate, fricative, aspirate };

    /**
     * A phoneme for the retro engine. [tran] is how long (ms) the formants take to
     * glide in from the sound before. Stops and affricates have a [closure], a
     * release [burst], then a voice onset time [vot] (stops) or frication [fric]
     * (affricates), in ms; the track fits these into the time the grid gives.
     */
    struct PhoneSpec
    {
        Kind kind = Kind::vowel;
        bool voiced = true;
        int tran = 45;
        Partial target;
        std::optional<Partial> endTarget;
        int closure = 0;
        int vot = 0;
        int fric = 0;
        std::optional<Partial> burst;

        bool sonorant() const { return kind == Kind::vowel || kind == Kind::diphthong || kind == Kind::nasal || kind == Kind::liquid || kind == Kind::glide; }
        bool obstruent() const { return kind == Kind::stop || kind == Kind::affricate || kind == Kind::fricative; }
    };

    /** The phoneme table of whackintalk: vowels after Peterson and Barney, consonants after Klatt. */
    namespace phones
    {
        const PhoneSpec& of (Ph ph, bool stressed);
        const Partial& voiceBar();
        const Partial& silence();
        const Partial& neutral();
    }

    /**
     * A voice of the retro engine: the same synthesizer and phoneme table with
     * other numbers. [formantScale] is the length of the vocal tract; [openQuotient]
     * and [tiltFc] the quality of the source; [breathiness] mixes in breath (dB) and
     * [flutter] a slow wobble of the pitch. A [melody] is sung over the song's
     * notes: semitones, one per syllable, starting again at every line.
     */
    struct Voice
    {
        std::string id, name, description;
        int note = 48;
        double formantScale = 1.0;
        double f1Scale = 1.0;
        double openQuotient = 0.5;
        double tiltFc = 5000.0;
        double breathiness = 0.0;
        double flutter = 0.0;
        bool whisper = false;
        std::vector<int> melody;
        double vibratoHz = 0.0;
        double vibratoCents = 0.0;
    };

    const std::vector<Voice>& voices();

    /** A synthesizer that speaks a frame, a block of samples at a time. */
    class FrameSynth
    {
    public:
        virtual ~FrameSynth() = default;
        virtual void render (const Frame& frame, std::vector<float>& out, int offset, int count) = 0;
    };

    /**
     * Renders [phones] in [voice]: the frames of the track a millisecond apart,
     * through the synthesizer that [makeSynth] makes for a start at a song time in
     * seconds, at [rate], resampled to [sampleRate].
     */
    Rendered renderTrack (const TimedPhones& phones, const Voice& voice, double sampleRate,
        const std::function<std::unique_ptr<FrameSynth> (double startSeconds)>& makeSynth);

    /** The cascade/parallel synthesizer of whackintalk: Klatt (1980) with the KLGLOTT88 source. */
    std::unique_ptr<FrameSynth> makeKlattSynth (int seed, double flutter, double vibratoHz, double vibratoCents, double startSeconds);

    /** The three tones of the software speech of 1982, in [bits] bits and steps of [stepRate] a second. */
    std::unique_ptr<FrameSynth> makeMicroSynth (int seed, int bits, double stepRate);
}

namespace rv
{
    /** Eighteen voices after the talking computers of the mid-1980s, seven of them singing a tune. */
    class RetroEngine : public VoiceEngine
    {
    public:
        RetroEngine();
        std::string id() const override { return "retro"; }
        const std::vector<VoiceInfo>& voices() const override { return list; }
        Rendered render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const override;

    private:
        std::vector<VoiceInfo> list;
    };

    /** Five home computer voices: the phonemes and timing of the retro engine, spoken with three tones. */
    class MicroEngine : public VoiceEngine
    {
    public:
        MicroEngine();
        std::string id() const override { return "micro"; }
        const std::vector<VoiceInfo>& voices() const override { return list; }
        Rendered render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const override;

    private:
        struct MicroVoice
        {
            std::string id, name, description;
            int note = 45;
            double mouth = 1.0, throat = 1.0;
            int bits = 4;
            double stepRate = 7350.0;
        };

        std::vector<MicroVoice> all;
        std::vector<VoiceInfo> list;
    };
}
