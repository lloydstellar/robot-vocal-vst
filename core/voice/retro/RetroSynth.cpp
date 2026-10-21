#include "voice/retro/Retro.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace rv::retro
{
    namespace
    {
        constexpr double pi = std::numbers::pi;

        int roundToInt (double x) { return static_cast<int> (std::floor (x + 0.5)); }

        /** Xorshift white noise in -1..1: the same song gives the same hiss every time. */
        class White
        {
        public:
            explicit White (int seed) : state (seed == 0 ? 0x1E3779B9u : static_cast<std::uint32_t> (seed)) {}

            double next()
            {
                auto x = state;
                x ^= x << 13;
                x ^= x >> 17;
                x ^= x << 5;
                state = x;
                return static_cast<double> (x) / 2'147'483'648.0 - 1;
            }

        private:
            std::uint32_t state;
        };

        /** Klatt's two-pole resonator, with unity gain at DC so a cascade keeps its level as the formants move. */
        class Resonator
        {
        public:
            void pole (double f, double bw)
            {
                const double r = std::exp (-pi * bw / rate);
                c = -r * r;
                b = 2 * r * std::cos (2 * pi * f / rate);
                a = 1 - b - c;
                /* the parallel branch wants unity gain at the peak, so A2 .. A6 mean what they say */
                peakNorm = 1 - r;
            }

            double process (double x)
            {
                const double y = a * x + b * y1 + c * y2;
                y2 = y1;
                y1 = y;
                return y;
            }

            double peak (double x) { return process (x) * peakNorm; }

        private:
            double a = 0.0, b = 0.0, c = 0.0, y1 = 0.0, y2 = 0.0, peakNorm = 1.0;
        };

        /** The two-zero antiresonator: the exact inverse of a resonator at the same frequency and bandwidth. */
        class AntiResonator
        {
        public:
            void zero (double f, double bw)
            {
                const double r = std::exp (-pi * bw / rate);
                const double c0 = -r * r;
                const double b0 = 2 * r * std::cos (2 * pi * f / rate);
                const double a0 = 1 - b0 - c0;
                a = 1 / a0;
                b = -b0 / a0;
                c = -c0 / a0;
            }

            double process (double x)
            {
                const double y = a * x + b * x1 + c * x2;
                x2 = x1;
                x1 = x;
                return y;
            }

        private:
            double a = 1.0, b = 0.0, c = 0.0, x1 = 0.0, x2 = 0.0;
        };

        class OnePole
        {
        public:
            void cutoff (double fc) { k = fc >= rate / 2.0 ? 1.0 : 1 - std::exp (-2 * pi * fc / rate); }

            double process (double x)
            {
                y += k * (x - y);
                return y;
            }

        private:
            double k = 1.0, y = 0.0;
        };

        /**
         * KLGLOTT88: over the open part of each period the glottal flow follows
         * 6.75 x² (1 - x), which peaks at 1 when x = 2/3, then it shuts. The open
         * quotient is the main knob for the quality of the voice: about 0.4 is
         * pressed and buzzy, 0.7 breathy.
         */
        class Glottis
        {
        public:
            double next (double f0, double oq)
            {
                if (f0 > 0)
                    hz = f0;
                if (! running)
                {
                    if (f0 <= 0)
                        return closed();
                    running = true;
                    phase = 0.0;
                    open = std::clamp (oq, 0.15, 0.9);
                }
                const double x = phase / open;
                if (x >= 1 && f0 <= 0)
                {
                    running = false;
                    return closed();
                }
                phase += hz / rate;
                if (phase >= 1)
                {
                    phase -= 1;
                    open = std::clamp (oq, 0.15, 0.9);
                }
                if (x >= 1)
                    return closed();
                openPhase = x;
                return 6.75 * x * x * (1 - x);
            }

            /** How far the glottis is through its open phase, 0 while it is closed. */
            double openPhase = 0.0;

        private:
            double closed()
            {
                openPhase = 0.0;
                return 0.0;
            }

            double phase = 0.0, open = 0.5, hz = 0.0;
            bool running = false;
        };

        /*
         * Branch balance, from the original: voicing has most of its energy low,
         * where the lips' difference takes it down, and frication sits at 3 to 6
         * kHz, where it lifts it. These trims (-16 dB on aspiration, -14 dB on
         * frication) bring the noise back in line; one per amplitude setting.
         */
        const std::array<double, 9> trim { 1.0, std::pow (10.0, -16 / 20.0), std::pow (10.0, -14 / 20.0), 1.0, 1.0, 1.0, 1.0, 1.0, 1.0 };
        constexpr double aspirationCutoff = 2200.0;
        /* the sixth parallel resonator only shapes the hiss of sibilants */
        constexpr double f6 = 4900.0;
        constexpr double b6 = 1000.0;

        /**
         * The cascade/parallel formant synthesizer of whackintalk, ported from
         * TypeScript by the app: Klatt (1980) with the KLGLOTT88 source.
         *
         *     pulse -> tilt --+--> cascade: nasal pole, nasal zero, F5 .. F1 --+
         *     noise -> breath-+  (aspiration, AH)                              +--> lips --> out
         *     noise ------------> parallel: bypass, F2 .. F6 (frication, AF) --+
         *
         * The pulse runs on a fractional phase, so a note is in tune, and when
         * voicing stops the open pulse runs to its end, so a vowel does not click.
         */
        class KlattSynth : public FrameSynth
        {
        public:
            KlattSynth (int seed, double f, double vHz, double vCents, double start)
                : flutter (f), vibratoHz (vHz), vibratoCents (vCents), startSeconds (start), noise (seed)
            {
                breath.cutoff (aspirationCutoff);
            }

            void render (const Frame& frame, std::vector<float>& out, int offset, int count) override
            {
                nasalPole.pole (frame[k::FNP], frame[k::BNP]);
                nasalZero.zero (frame[k::FNZ], frame[k::BNZ]);
                /* high formant first, so the hottest one (low and narrow) comes last */
                for (int j = 0; j < 5; ++j)
                    cascade[static_cast<std::size_t> (j)].pole (frame[static_cast<std::size_t> (k::F5 - j)], frame[static_cast<std::size_t> (k::B5 - j)]);
                for (int j = 0; j < 4; ++j)
                    parallel[static_cast<std::size_t> (j)].pole (frame[static_cast<std::size_t> (k::F2 + j)], frame[static_cast<std::size_t> (k::B2 + j)]);
                parallel[4].pole (f6, b6);
                tilt.cutoff (frame[k::TILT]);

                for (std::size_t j = 0; j < to.size(); ++j)
                {
                    to[j] = linear (frame[static_cast<std::size_t> (k::amplitudes[j])]) * trim[j];
                    step[j] = (to[j] - from[j]) / count;
                }
                const double f0 = frame[k::F0];
                const double oq = frame[k::OQ];
                const bool voiced = f0 > 0 && to[0] > 0;
                auto& g = from;

                for (int i = 0; i < count; ++i)
                {
                    for (std::size_t j = 0; j < g.size(); ++j)
                        g[j] += step[j];
                    const double pulse = glottis.next (f0 > 0 ? f0 * wobble() : 0.0, oq);
                    const double voicing = tilt.process (pulse) * g[0];

                    const double raw = noise.next();
                    /* in z, v and zh the air, and so the noise, pulses with the glottis */
                    const double modulation = voiced ? 0.4 + 0.6 * glottis.openPhase : 1.0;
                    const double aspiration = breath.process (raw) * g[1] * modulation;
                    const double frication = raw * g[2] * modulation;

                    double c = nasalZero.process (nasalPole.process (voicing + aspiration));
                    for (auto& r : cascade)
                        c = r.process (c);

                    /* alternating signs, so neighbouring resonances add up instead of cancelling on their skirts */
                    const double p = frication * g[8] + g[3] * parallel[0].peak (frication) - g[4] * parallel[1].peak (frication)
                                   + g[5] * parallel[2].peak (frication) - g[6] * parallel[3].peak (frication) + g[7] * parallel[4].peak (frication);

                    /* the lips: a first difference, +6 dB per octave */
                    const double x = c + p;
                    out[static_cast<std::size_t> (offset + i)] = static_cast<float> (x - lips);
                    lips = x;
                    ++sample;
                }
                from = to;
            }

        private:
            /** Flutter (Klatt's three slow sines, so a held vowel is not a test tone) and vibrato, as a factor on the pitch. */
            double wobble() const
            {
                if (flutter <= 0 && vibratoHz <= 0)
                    return 1.0;
                const double t = startSeconds + static_cast<double> (sample) / rate;
                double m = 1.0;
                if (flutter > 0)
                    m *= 1 + flutter * 0.01 * (std::sin (2 * pi * 12.7 * t) + std::sin (2 * pi * 7.1 * t) + std::sin (2 * pi * 4.7 * t)) / 3;
                if (vibratoHz > 0)
                    m *= std::pow (2.0, vibratoCents / 1200 * std::sin (2 * pi * vibratoHz * t));
                return m;
            }

            double flutter, vibratoHz, vibratoCents, startSeconds;
            Glottis glottis;
            White noise;
            Resonator nasalPole;
            AntiResonator nasalZero;
            std::array<Resonator, 5> cascade, parallel;
            OnePole tilt, breath;
            double lips = 0.0;
            std::array<double, 9> from {}, to {}, step {};
            std::int64_t sample = 0;
        };

        /** A two-pole resonator with unity gain at its peak, for shaping noise. */
        class Peak
        {
        public:
            void pole (double f, double bw)
            {
                const double r = std::exp (-pi * bw / rate);
                c = -r * r;
                b = 2 * r * std::cos (2 * pi * std::min (f, rate * 0.45) / rate);
                a = 1 - b - c;
                norm = 1 - r;
            }

            double peak (double x)
            {
                const double y = a * x + b * y1 + c * y2;
                y2 = y1;
                y1 = y;
                return y * norm;
            }

        private:
            double a = 0.0, b = 0.0, c = 0.0, y1 = 0.0, y2 = 0.0, norm = 1.0;
        };

        constexpr double voiceGain = 0.45;
        constexpr double hissGain = 0.2;
        constexpr double aspirationLevel = 0.5;
        constexpr double outputGain = 0.5;

        /**
         * Speech the way a home computer of 1982 made it in software, without a
         * single filter: three oscillators at the first three formants, two sines
         * and a square, all started again at every pulse of the voice, so each
         * period is a burst of three tones. Levels, the sine and the sum have
         * [bits] bits; the voice moves in steps of about [stepRate] a second; hiss
         * is 1-bit noise. That is the method of S.A.M. (1982) as the README of its
         * C port describes it; nothing else is taken from S.A.M.: the formants and
         * levels come from the retro phoneme table, the rest from Klatt (1980).
         *
         * Every period is a whole number of steps, so all the grit of the coarse
         * steps is harmonic and the voice buzzes instead of rattling; the step
         * clock is set per note to keep it in tune.
         */
        class MicroSynth : public FrameSynth
        {
        public:
            MicroSynth (int seed, int b, double s)
                : bits (b), stepRate (s), amplitudeSteps ((1 << b) - 1.0), sineSteps ((1 << (b - 1)) - 1.0), noise (seed)
            {
                for (int i = 0; i < 256; ++i)
                    sine[static_cast<std::size_t> (i)] = roundToInt (std::sin (2 * pi * i / 256) * sineSteps) / sineSteps;
            }

            void render (const Frame& frame, std::vector<float>& out, int offset, int count) override
            {
                voicedLevels (frame);
                target[3] = hissLevel (frame);
                for (int j = 0; j < 4; ++j)
                    parallel[static_cast<std::size_t> (j)].pole (frame[static_cast<std::size_t> (k::F2 + j)], frame[static_cast<std::size_t> (k::B2 + j)]);
                parallel[4].pole (f6, b6);
                for (int j = 0; j < 3; ++j)
                    breath[static_cast<std::size_t> (j)].pole (frame[static_cast<std::size_t> (k::F1 + j)], frame[static_cast<std::size_t> (k::B1 + j)] * 2);
                for (int j = 0; j < 3; ++j)
                    formant[static_cast<std::size_t> (j)] = frame[static_cast<std::size_t> (k::F1 + j)];
                for (std::size_t j = 0; j < 4; ++j)
                    delta[j] = (target[j] - gain[j]) / count;
                const bool fricative = frame[k::AF] > 0;

                for (int i = 0; i < count; ++i)
                {
                    for (std::size_t j = 0; j < 4; ++j)
                        gain[j] += delta[j];
                    const double v = voice (frame[k::F0]);
                    const double h = hiss (frame);
                    /* in z, v and zh the hiss rides on the voice, at half strength in the first half of each period (Klatt 1980) */
                    double x;
                    if (! running)
                        x = h;
                    else if (fricative)
                        x = v * voiceGain + h * (index < period / 2 ? 0.5 : 1.0);
                    else
                        x = v * voiceGain;
                    out[static_cast<std::size_t> (offset + i)] = static_cast<float> (dac (x) * outputGain);
                }
            }

        private:
            /** One sample of the voice: the steps it covers, each for as long as it covers them. */
            double voice (double pitch)
            {
                /* when the voice stops, it fades out on the pitch it had */
                const double hz = pitch > 0 ? pitch : f0;
                /* gains that glide to zero can stop a hair above it; that is silence too */
                if (hz <= 0 || gain[0] + gain[1] + gain[2] <= 1e-9)
                {
                    running = false;
                    return 0.0;
                }
                if (! running)
                {
                    running = true;
                    pulse (hz);
                }
                double left = 1.0;
                double sum = 0.0;
                while (left > 1e-9)
                {
                    const double take = std::min (left, length - pos);
                    sum += value * take;
                    pos += take;
                    left -= take;
                    if (pos >= length - 1e-9)
                    {
                        pos = 0.0;
                        ++index;
                        if (index >= period)
                            pulse (hz);
                        else
                            value = stepValue();
                    }
                }
                return sum;
            }

            /** A new pulse: a period of whole steps at [pitch], every oscillator back at the start. */
            void pulse (double pitch)
            {
                f0 = pitch;
                period = std::max (2, roundToInt (stepRate / pitch));
                length = rate / (period * pitch);
                pos = 0.0;
                index = 0;
                value = stepValue();
            }

            /** The value of the step [index] of the period: the three oscillators where they are at its start. */
            double stepValue() const
            {
                const double t = index / (period * f0);
                return level (gain[0]) * sine[wrap (formant[0] * t)] + level (gain[1]) * sine[wrap (formant[1] * t)]
                     + level (gain[2]) * (std::fmod (formant[2] * t, 1.0) < 0.5 ? 1.0 : -1.0);
            }

            /** One sample of hiss: the sign of the shaped noise, at the noise's level in [bits] bits. */
            double hiss (const Frame& frame)
            {
                const double raw = noise.next();
                double h = 0.0;
                if (frame[k::AF] > 0)
                    h += raw * linear (frame[k::AB]) + linear (frame[k::A2]) * parallel[0].peak (raw) - linear (frame[k::A3]) * parallel[1].peak (raw)
                       + linear (frame[k::A4]) * parallel[2].peak (raw) - linear (frame[k::A5]) * parallel[3].peak (raw) + linear (frame[k::A6]) * parallel[4].peak (raw);
                if (frame[k::AH] > 0)
                    h += breath[0].peak (raw) + breath[1].peak (raw) * 0.7 + breath[2].peak (raw) * 0.5;
                /* the lips: +6 dB per octave, as in the Klatt model; only the sign is kept */
                const double x = h - lips;
                lips = h;
                if (gain[3] <= 0)
                    return 0.0;
                return (x >= 0 ? 1.0 : -1.0) * level (gain[3]);
            }

            /** How loud the hiss of [frame] is, with the range in dB halved so the faint f and th keep a step of their own. */
            static double hissLevel (const Frame& frame)
            {
                double band = linear (frame[k::AB]);
                for (int i = k::A2; i <= k::A6; ++i)
                    band = std::max (band, linear (frame[static_cast<std::size_t> (i)]));
                const double loudest = std::max (linear (frame[k::AF]) * band, linear (frame[k::AH]) * aspirationLevel);
                return std::sqrt (loudest) * hissGain;
            }

            /** The output in [bits] bits, the levels of a DAC, half a step either side of zero. Silence stays silent. */
            double dac (double x) const
            {
                if (x == 0.0)
                    return 0.0;
                const double half = static_cast<double> (1 << (bits - 1));
                return (std::floor (std::clamp (x, -1.0, 1.0 - 1e-9) * half) + 0.5) / half;
            }

            /** A level of 0..1 in [bits] bits. */
            double level (double v) const { return roundToInt (std::clamp (v, 0.0, 1.0) * amplitudeSteps) / amplitudeSteps; }

            static std::size_t wrap (double cycles) { return static_cast<std::size_t> (static_cast<int> (std::fmod (cycles, 1.0) * 256) & 255); }

            /** The levels of the three oscillators for [frame], 0..1: what the Klatt model gives at each formant. */
            void voicedLevels (const Frame& frame)
            {
                const double av = linear (frame[k::AV]);
                if (av <= 0)
                {
                    for (std::size_t j = 0; j < 3; ++j)
                        target[j] = 0.0;
                    return;
                }
                double top = 0.0;
                for (int j = 0; j < 3; ++j)
                {
                    const double f = frame[static_cast<std::size_t> (k::F1 + j)];
                    double g = 1 / f;
                    for (int m = 0; m < 5; ++m)
                        g *= gainAt (f, frame[static_cast<std::size_t> (k::F1 + m)], frame[static_cast<std::size_t> (k::B1 + m)]);
                    g *= gainAt (f, frame[k::FNP], frame[k::BNP]) / gainAt (f, frame[k::FNZ], frame[k::BNZ]);
                    const double db = 20 * std::log10 (g);
                    if (j == 0)
                        top = db;
                    target[static_cast<std::size_t> (j)] = av * std::pow (10.0, (db - top) * 0.5 / 20);
                }
            }

            /** |H(f)| of a Klatt resonator at [fc] with bandwidth [bw], unity at DC. */
            static double gainAt (double f, double fc, double bw)
            {
                const double s = pi * bw;
                const double w = 2 * pi * fc;
                const double x = 2 * pi * f;
                return (s * s + w * w) / std::hypot (s * s + w * w - x * x, 2 * s * x);
            }

            int bits;
            double stepRate, amplitudeSteps, sineSteps;
            std::array<double, 256> sine {};
            bool running = false;
            int period = 0;
            double length = 1.0, pos = 0.0;
            int index = 0;
            double value = 0.0, f0 = 0.0;
            std::array<double, 3> formant {};
            White noise;
            std::array<Peak, 5> parallel;
            std::array<Peak, 3> breath;
            double lips = 0.0;
            std::array<double, 4> gain {}, target {}, delta {};
        };
    }

    std::unique_ptr<FrameSynth> makeKlattSynth (int seed, double flutter, double vibratoHz, double vibratoCents, double startSeconds)
    {
        return std::make_unique<KlattSynth> (seed, flutter, vibratoHz, vibratoCents, startSeconds);
    }

    std::unique_ptr<FrameSynth> makeMicroSynth (int seed, int bits, double stepRate) { return std::make_unique<MicroSynth> (seed, bits, stepRate); }
}

namespace rv
{
    RetroEngine::RetroEngine()
    {
        for (const auto& v : retro::voices())
            list.push_back ({ id() + "/" + v.id, v.name, "WHACKINTALK", v.description, v.note });
    }

    Rendered RetroEngine::render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const
    {
        const auto name = voiceId.substr (voiceId.find ('/') + 1);
        const auto& all = retro::voices();
        const auto found = std::find_if (all.begin(), all.end(), [&] (const retro::Voice& v) { return v.id == name; });
        const auto& voice = found != all.end() ? *found : all.front();
        return retro::renderTrack (phones, voice, sampleRate, [&] (double start) {
            return retro::makeKlattSynth (seed, voice.flutter, voice.vibratoHz, voice.vibratoCents, start);
        });
    }

    MicroEngine::MicroEngine()
    {
        all = {
            { "home", "HOME MICRO", "Three tones restarted on every pulse, 4-bit: the software voice of the early home computers", 45 },
            { "stuffed", "STUFFED", "A low mouth and a blocked nose", 41, 0.84, 0.88 },
            { "tinybot", "TINY BOT", "A very small robot", 50, 1.45, 1.4 },
            { "visitor", "VISITOR", "A long throat and a tiny mouth, from far away", 47, 1.5, 1.15 },
            { "crisp", "CRISP MICRO", "The same three tones in 8 bits and twice the steps: cleaner, still a machine", 43, 1.0, 1.0, 8, 14'700.0 },
        };
        for (const auto& v : all)
            list.push_back ({ id() + "/" + v.id, v.name, "8-BIT", v.description, v.note });
    }

    Rendered MicroEngine::render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const
    {
        const auto name = voiceId.substr (voiceId.find ('/') + 1);
        const auto found = std::find_if (all.begin(), all.end(), [&] (const MicroVoice& v) { return v.id == name; });
        const auto& micro = found != all.end() ? *found : all.front();
        /* the retro engine's settings that the track needs: tract size from the throat, the first formant from the mouth */
        retro::Voice track;
        track.id = micro.id;
        track.note = micro.note;
        track.formantScale = micro.throat;
        track.f1Scale = micro.mouth / micro.throat;
        track.openQuotient = 0.5;
        track.tiltFc = 5000.0;
        track.flutter = 0.0;
        return retro::renderTrack (phones, track, sampleRate, [&] (double) { return retro::makeMicroSynth (seed, micro.bits, micro.stepRate); });
    }
}
