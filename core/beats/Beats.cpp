#include "beats/Beats.h"

#include "dsp/Biquad.h"

#include <cmath>
#include <numbers>

namespace rv::beats
{
    namespace
    {
        constexpr double pi = std::numbers::pi;

        /** The six oscillator pitches of the classic analogue cymbal and hat circuit. */
        constexpr std::array<double, 6> metalPitches { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };

        /** How loud each drum sits in the mix, as in the app. */
        constexpr std::array<float, drumCount> levels { 0.9f, 0.55f, 0.5f, 0.28f, 0.25f, 0.3f, 0.5f, 0.5f };

        template <typename Sample>
        std::vector<float> make (double rate, double seconds, Sample sample)
        {
            std::vector<float> out (static_cast<std::size_t> (rate * seconds));
            for (std::size_t i = 0; i < out.size(); ++i)
                out[i] = static_cast<float> (sample (static_cast<double> (i) / rate, i));
            return out;
        }

        std::vector<float> kick (double rate)
        {
            Noise noise (11);
            double phase = 0.0;
            return make (rate, 0.6, [&] (double t, std::size_t) {
                const double f = 48.0 + 120.0 * std::exp (-t / 0.03);
                phase += 2 * pi * f / rate;
                const double body = std::sin (phase) * std::exp (-t / 0.42);
                const double click = noise.next() * std::exp (-t / 0.0015) * 0.3;
                return std::tanh ((body + click) * 1.6) * 0.9;
            });
        }

        std::vector<float> snare (double rate)
        {
            Noise noise (22);
            auto hp = Biquad::highPass (1800.0, 0.7, rate);
            return make (rate, 0.3, [&] (double t, std::size_t) {
                const double tone = (std::sin (2 * pi * 185 * t) * 0.6 + std::sin (2 * pi * 330 * t) * 0.4) * std::exp (-t / 0.06);
                const double hiss = hp.process (noise.next()) * std::exp (-t / 0.13);
                return (tone * 0.55 + hiss * 0.8) * 0.8;
            });
        }

        std::vector<float> clap (double rate)
        {
            Noise noise (33);
            auto bp = Biquad::bandPass (1150.0, 1.2, rate);
            return make (rate, 0.35, [&] (double t, std::size_t) {
                double bursts = 0.0;
                for (const double s : { 0.0, 0.011, 0.022 })
                    bursts += t >= s ? std::exp (-(t - s) / 0.006) : 0.0;
                const double tail = t >= 0.03 ? std::exp (-(t - 0.03) / 0.12) * 0.7 : 0.0;
                return bp.process (noise.next()) * (bursts + tail) * 2.2;
            });
        }

        std::vector<float> metal (double rate, double decay, double gain)
        {
            auto bp = Biquad::bandPass (7600.0, 1.4, rate);
            auto hp = Biquad::highPass (6200.0, 0.7, rate);
            std::array<double, metalPitches.size()> phases {};
            return make (rate, decay * 5, [&] (double t, std::size_t) {
                double sum = 0.0;
                for (std::size_t k = 0; k < metalPitches.size(); ++k)
                {
                    phases[k] += metalPitches[k] * 1.7 / rate;
                    if (phases[k] >= 1)
                        phases[k] -= 1;
                    sum += phases[k] < 0.5 ? 1.0 : -1.0;
                }
                return hp.process (bp.process (sum / static_cast<double> (metalPitches.size()))) * std::exp (-t / decay) * 1.6 * gain;
            });
        }

        std::vector<float> cowbell (double rate)
        {
            auto bp = Biquad::bandPass (2640.0, 2.5, rate);
            double p1 = 0.0, p2 = 0.0;
            return make (rate, 0.4, [&] (double t, std::size_t) {
                p1 = std::fmod (p1 + 540.0 / rate, 1.0);
                p2 = std::fmod (p2 + 800.0 / rate, 1.0);
                const double square = (p1 < 0.5 ? 1.0 : -1.0) + (p2 < 0.5 ? 1.0 : -1.0);
                const double envelope = 0.6 * std::exp (-t / 0.012) + 0.4 * std::exp (-t / 0.11);
                return bp.process (square) * envelope * 1.4;
            });
        }

        std::vector<float> rim (double rate)
        {
            auto bp = Biquad::bandPass (1700.0, 3.0, rate);
            return make (rate, 0.06, [&] (double t, std::size_t i) {
                return bp.process (i < 3 ? 1.0 : 0.0) * 6.0 * std::exp (-t / 0.012) + std::sin (2 * pi * 480 * t) * std::exp (-t / 0.008) * 0.3;
            });
        }

        std::vector<float> tom (double rate)
        {
            double phase = 0.0;
            return make (rate, 0.45, [&] (double t, std::size_t) {
                phase += 2 * pi * (110.0 + 60.0 * std::exp (-t / 0.05)) / rate;
                return std::sin (phase) * std::exp (-t / 0.2) * 0.8;
            });
        }

        BeatPattern pattern (std::string id, std::string name, std::vector<std::pair<Drum, std::string>> tracks, int bpmMin, int bpmMax)
        {
            BeatPattern p { std::move (id), std::move (name), {}, bpmMin, bpmMax };
            for (auto& [drum, steps] : tracks)
                p.tracks[static_cast<std::size_t> (drum)] = std::move (steps);
            return p;
        }
    }

    const std::vector<BeatPattern>& BeatPattern::all()
    {
        static const std::vector<BeatPattern> patterns {
            pattern ("electro1", "ELECTRO 1", { { Drum::kick, "x.....x...x....." }, { Drum::clap, "....x.......x..." }, { Drum::hat, "x.o.x.o.x.o.x.o." }, { Drum::cowbell, "..o.....o.o...o." } }, 110, 130),
            pattern ("electro2", "ELECTRO 2", { { Drum::kick, "x..x..x...x..x.." }, { Drum::snare, "....x.......x..." }, { Drum::hat, "xoxoxoxoxoxoxo.." }, { Drum::openHat, "..............x." } }, 115, 135),
            pattern ("boombap", "BOOM BAP", { { Drum::kick, "x.......x.x....." }, { Drum::snare, "....x.......x..." }, { Drum::hat, "x.x.x.x.x.x.x.x." }, { Drum::rim, ".......o......o." } }, 84, 100),
            pattern ("halftime", "HALF TIME", { { Drum::kick, "x......x..x....." }, { Drum::snare, "........x......." }, { Drum::hat, "xoxoxoxoxoxoxxxx" } }, 130, 160),
            pattern ("house", "HOUSE", { { Drum::kick, "x...x...x...x..." }, { Drum::clap, "....x.......x..." }, { Drum::openHat, "..x...x...x...x." }, { Drum::hat, "o.o.o.o.o.o.o.o." } }, 118, 128),
            pattern ("techno", "TECHNO", { { Drum::kick, "x...x...x...x..." }, { Drum::hat, "oxooxoxooxoxoxox" }, { Drum::rim, "......o.......o." }, { Drum::tom, "...........o...." } }, 125, 140),
            pattern ("click", "CLICK", { { Drum::rim, "x...o...o...o..." } }, 40, 240),
        };
        return patterns;
    }

    const BeatPattern& BeatPattern::byId (const std::string& id)
    {
        for (const auto& p : all())
            if (p.id == id)
                return p;
        return all().front();
    }

    std::vector<float> drumSound (Drum drum, double rate)
    {
        switch (drum)
        {
            case Drum::kick: return kick (rate);
            case Drum::snare: return snare (rate);
            case Drum::clap: return clap (rate);
            case Drum::hat: return metal (rate, 0.045, 1.0);
            case Drum::openHat: return metal (rate, 0.32, 0.8);
            case Drum::cowbell: return cowbell (rate);
            case Drum::rim: return rim (rate);
            case Drum::tom: return tom (rate);
        }
        return {};
    }

    void BeatPlayer::prepare (double sampleRate)
    {
        for (int d = 0; d < drumCount; ++d)
            kit[static_cast<std::size_t> (d)] = drumSound (static_cast<Drum> (d), sampleRate);
        reset();
    }

    void BeatPlayer::reset()
    {
        for (auto& h : hits)
            h.active = false;
    }

    void BeatPlayer::start (int drum, int offset, float gain)
    {
        for (auto& h : hits)
            if (! h.active)
            {
                h = { drum, -offset, gain, true };
                return;
            }
    }

    void BeatPlayer::process (const BeatPattern& pattern, bool play, double fromBeat, double samplesPerBeat, double swing, float gain,
        float* const* out, int channels, int frames)
    {
        if (play && samplesPerBeat > 0.0)
        {
            /* the 16ths in this block, the second and fourth of a beat moved by the swing */
            const double toBeat = fromBeat + frames / samplesPerBeat;
            const auto first = static_cast<long long> (std::floor (fromBeat * 4.0)) - 1;
            const auto last = static_cast<long long> (std::ceil (toBeat * 4.0));
            for (auto n = first; n <= last; ++n)
            {
                const double at = n / 4.0 + (n % 2 != 0 ? (swing - 0.5) * 0.5 : 0.0);
                if (at < fromBeat || at >= toBeat)
                    continue;
                const auto step = static_cast<std::size_t> (((n % 16) + 16) % 16);
                const auto offset = static_cast<int> (std::lround ((at - fromBeat) * samplesPerBeat));
                for (int d = 0; d < drumCount; ++d)
                {
                    const auto& track = pattern.tracks[static_cast<std::size_t> (d)];
                    if (track.size() != 16)
                        continue;
                    const char c = track[step];
                    if (c == 'x' || c == 'o')
                        start (d, offset, (c == 'x' ? 1.0f : 0.5f) * levels[static_cast<std::size_t> (d)] * gain);
                }
            }
        }

        for (auto& h : hits)
        {
            if (! h.active)
                continue;
            const auto& sound = kit[static_cast<std::size_t> (h.drum)];
            const int length = static_cast<int> (sound.size());
            for (int i = std::max (0, -h.position); i < frames; ++i)
            {
                const int index = h.position + i;
                if (index >= length)
                    break;
                const float v = sound[static_cast<std::size_t> (index)] * h.gain;
                for (int ch = 0; ch < channels; ++ch)
                    out[ch][i] += v;
            }
            h.position += frames;
            if (h.position >= length)
                h.active = false;
        }
    }
}
