#pragma once

#include "dsp/Effect.h"
#include "dsp/Oscillators.h"

#include <string>
#include <tuple>
#include <vector>

/*
 * The robot effects of the app (docs/research/06 describes the hardware each
 * one is modelled on), their movement and their room. Every effect renders a
 * whole buffer at once, the same way every time.
 */
namespace rv::fx
{
    using Buffer = std::vector<float>;

    /** Ring modulation with a low sine and a lift in the middle: the tin voice of television robots. */
    class RingMod : public Effect
    {
    public:
        RingMod (double hz = 30.0, double drive = 2.0) : hz (hz), drive (drive) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        double hz, drive;
    };

    /** A feedback comb: a very short echo that rings at 1 / delay, metallic (in a key, on its nearest note), plus an optional slapback echo. */
    class Comb : public Effect
    {
    public:
        Comb (double delayMs = 4.0, double feedback = 0.6, double mix = 0.6, int slapSixteenths = 0, double slapMix = 0.3)
            : delayMs (delayMs), feedback (feedback), mix (mix), slapSixteenths (slapSixteenths), slapMix (slapMix) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        double delayMs, feedback, mix;
        int slapSixteenths;
        double slapMix;
    };

    /**
     * Fewer samples and fewer steps: the grain of early digital audio. The steps
     * are counted from the loudest moment, so the grain is the same for every voice.
     */
    class Crusher : public Effect
    {
    public:
        Crusher (int rate = 11'025, int bits = 8) : rate (rate), bits (bits) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        int rate, bits;
    };

    /** A phaser of six all-pass stages whose sweep takes [barsPerCycle] bars. */
    class Phaser : public Effect
    {
    public:
        Phaser (double barsPerCycle = 1.0, double mix = 0.5, double low = 300.0, double high = 2600.0, double feedback = 0.55)
            : barsPerCycle (barsPerCycle), low (low), high (high), feedback (feedback), mix (mix) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        double barsPerCycle, low, high, feedback, mix;
    };

    /** A short delay swept by a slow wave and fed back: the jet sound of a flanger. */
    class Flanger : public Effect
    {
    public:
        Flanger (double barsPerCycle = 2.0, double depthMs = 3.0, double feedback = 0.6) : barsPerCycle (barsPerCycle), depthMs (depthMs), feedback (feedback) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        double barsPerCycle, depthMs, feedback;
    };

    /** A gate in 16th notes: `x` open, `.` closed, with 3 ms edges; the pattern repeats every bar. */
    class Gate : public Effect
    {
    public:
        explicit Gate (std::string pattern = "xx.xx.x.xx.xx.x.") : pattern (std::move (pattern)) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        std::string pattern;
    };

    /** Soft saturation. */
    class Drive : public Effect
    {
    public:
        explicit Drive (double amount = 3.0) : amount (amount) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        double amount;
    };

    /** A chain of filters set once: high-pass, low-pass and bells (frequency, q, gain in dB). */
    class Eq : public Effect
    {
    public:
        Eq (double highPass = 0.0, double lowPass = 0.0, std::vector<std::tuple<double, double, double>> bells = {})
            : highPass (highPass), lowPass (lowPass), bells (std::move (bells)) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        double highPass, lowPass;
        std::vector<std::tuple<double, double, double>> bells;
    };

    /**
     * Sets the voice to one working level before a robot effect: the engines
     * speak at levels up to 40 dB apart. The level is the RMS of the voice where
     * it sounds: its 20 ms frames within 40 dB of the loudest.
     */
    class Level : public Effect
    {
    public:
        explicit Level (double db = -20.0) : db (db) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        double db;
    };

    /** A compressor: levels above the threshold grow only 1 / ratio as fast; keeps robot words even. */
    class Compressor : public Effect
    {
    public:
        Compressor (double thresholdDb = -20.0, double ratio = 4.0, double attackMs = 5.0, double releaseMs = 80.0)
            : thresholdDb (thresholdDb), ratio (ratio), attackMs (attackMs), releaseMs (releaseMs) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        double thresholdDb, ratio, attackMs, releaseMs;
    };

    /** Applies effects one after the other. */
    class Chain : public Effect
    {
    public:
        explicit Chain (std::vector<std::shared_ptr<const Effect>> effects) : effects (std::move (effects)) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        std::vector<std::shared_ptr<const Effect>> effects;
    };

    /**
     * Closes [out] where the voice [voice] is silent: an envelope with a fast
     * attack and a short release, so a vocoder or a chip cannot smear one
     * syllable into the rest before the next. Keeps robot rap tight.
     */
    Buffer followVoice (Buffer out, const Buffer& voice, double rate, double releaseMs = 20.0);

    /**
     * A channel vocoder in the manner of the hardware of the late 1970s and of the
     * Brazen Head: the voice split into bands, an envelope follower on each, the
     * same bands of the carrier opened by them. The hiss of s, t and sh goes past
     * through a high-pass, and where the voice is noise the carrier turns to noise
     * as well, the unvoiced switch of the studio vocoders.
     */
    struct VocoderSettings
    {
        int bands = 20;
        double low = 130.0;
        double high = 7400.0;
        double q = 6.5;
        double attackMs = 1.0;
        double releaseMs = 10.0;
        Carrier carrier = Carrier::saw;
        int octave = 0;
        double hiss = 0.5;
        double dry = 0.0;
        /** Release of the gate that follows the voice; 0 lets the bands ring out freely. */
        double tightMs = 20.0;
    };

    class Vocoder : public Effect
    {
    public:
        explicit Vocoder (VocoderSettings settings = {}) : s (settings) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        VocoderSettings s;
    };

    /**
     * A talkbox: the shape of the mouth (an LPC filter measured from the voice
     * every 8 ms) is put on a synthesizer carrier, after the design of mda
     * TalkBox. [hiss] adds the high-passed voice for the consonants.
     */
    class Talkbox : public Effect
    {
    public:
        Talkbox (Carrier carrier = Carrier::saw, double hiss = 0.0, int order = 24, int octave = 0) : carrier (carrier), order (order), hiss (hiss), octave (octave) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        Carrier carrier;
        int order;
        double hiss;
        int octave;
    };

    /**
     * The sound of a 1978 speech chip such as the TMS5100: the voice measured as
     * 10-pole LPC at 8 kHz in 25 ms frames, every value squeezed into the chip's
     * few bits, and spoken again through a lattice filter from the chip's chirp
     * (US patent 4,209,836, as tabulated in MAME, BSD-3-Clause) at the song's pitch.
     */
    class LpcChip : public Effect
    {
    public:
        explicit LpcChip (int bitsOut = 8) : bitsOut (bitsOut) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        int bitsOut;
    };

    /** Three slowly drifting copies of the voice, as the string and choir ensembles of 1979. */
    class Ensemble : public Effect
    {
    public:
        explicit Ensemble (double mix = 0.5) : mix (mix) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        double mix;
    };

    /** A resonant low-pass that opens and closes once every [barsPerCycle] bars: the wah of a synthesizer filter. */
    class FilterSweep : public Effect
    {
    public:
        FilterSweep (double barsPerCycle = 2.0, double low = 350.0, double high = 6000.0, double q = 3.5) : barsPerCycle (barsPerCycle), low (low), high (high), q (q) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        double barsPerCycle, low, high, q;
    };

    /** At the end of every [everyBars] bars, the last 16ths repeat the first 16th of that stretch: a drum machine's roll. */
    class BeatRepeat : public Effect
    {
    public:
        BeatRepeat (int everyBars = 2, int fillSixteenths = 4) : everyBars (everyBars), fillSixteenths (fillSixteenths) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        int everyBars, fillSixteenths;
    };

    /** A tape stop on the last word of every line: it slows to a standstill, then the line is silent. */
    class TapeStop : public Effect
    {
    public:
        Buffer process (const Buffer& x, const FxContext& ctx) const override;
    };

    /**
     * A delay on the beat: echoes [beats] beats apart, each darker and thinner, as
     * on a tape echo. With [onlyLineEnds] only the last syllable of every line is
     * sent: the echo throw of rap records.
     */
    struct DelaySettings
    {
        double beats = 0.75;
        double feedback = 0.4;
        double mix = 0.35;
        double highCut = 4500.0;
        double lowCut = 250.0;
        bool saturate = false;
        bool onlyLineEnds = false;
    };

    class BeatDelay : public Effect
    {
    public:
        explicit BeatDelay (DelaySettings settings) : s (settings) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        DelaySettings s;
    };

    /**
     * A plate reverb after Freeverb (Jezar, public domain): eight damped combs in
     * parallel, four all-passes in a row. [gateBeats] above zero cuts the tail that
     * long after the voice stops: the gated reverb of the 1980s. The context's
     * spaceTime stretches the decay and the gate.
     */
    struct PlateSettings
    {
        double room = 0.6;
        double damping = 0.45;
        double mix = 0.2;
        double preDelayMs = 12.0;
        double gateBeats = 0.0;
        /** Extra samples on every delay, 23 for the right side of a stereo pair as in Freeverb. */
        int spread = 0;
    };

    class Plate : public Effect
    {
    public:
        explicit Plate (PlateSettings settings) : s (settings) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        PlateSettings s;
    };

    /** The reverb of the first word of every line, played backwards, so it grows into the line. */
    class ReverseSwell : public Effect
    {
    public:
        ReverseSwell (double room = 0.9, double mix = 0.6) : room (room), mix (mix) {}
        Buffer process (const Buffer& x, const FxContext& ctx) const override;

    private:
        double room, mix;
    };

    /** 1 inside the song frame [ranges], 0 elsewhere, with 5 ms edges. */
    Buffer rangeMask (std::size_t size, const FxContext& ctx, const std::vector<FrameRange>& ranges);

    /** Echoes that jump from left to right and back, darker every time. The voice stays in the middle. */
    class PingPong : public StereoEffect
    {
    public:
        PingPong (double beats, double feedback = 0.45, double mix = 0.45, double highCut = 4200.0, double lowCut = 300.0)
            : beats (beats), feedback (feedback), mix (mix), highCut (highCut), lowCut (lowCut) {}
        Channels process (const Channels& channels, const FxContext& ctx) const override;

    private:
        double beats, feedback, mix, highCut, lowCut;
    };

    /** Two slowly drifting copies of the voice, one on each side. */
    class WideChorus : public StereoEffect
    {
    public:
        explicit WideChorus (double mix = 0.5) : mix (mix) {}
        Channels process (const Channels& channels, const FxContext& ctx) const override;

    private:
        double mix;
    };

    /** The voice moves from side to side once every [beatsPerCycle] beats, in time with the song. */
    class AutoPan : public StereoEffect
    {
    public:
        explicit AutoPan (double beatsPerCycle = 4.0, double depth = 0.8) : beatsPerCycle (beatsPerCycle), depth (depth) {}
        Channels process (const Channels& channels, const FxContext& ctx) const override;

    private:
        double beatsPerCycle, depth;
    };

    /** The plate in stereo: the right side's delays are 23 samples longer, as in Freeverb. */
    class StereoPlate : public StereoEffect
    {
    public:
        explicit StereoPlate (double room = 0.75, double mix = 0.22) : room (room), mix (mix) {}
        Channels process (const Channels& channels, const FxContext& ctx) const override;

    private:
        double room, mix;
    };
}
