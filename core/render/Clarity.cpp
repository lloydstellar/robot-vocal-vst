#include "render/Clarity.h"

#include "dsp/Biquad.h"
#include "render/Excitation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>

namespace rv
{
    namespace
    {
        constexpr double mostCutDb = 12.0;
        constexpr double splitHz = 2500.0;
        constexpr int deEssRampMs = 5;
        constexpr double lowCutHz = 90.0;
        constexpr double presenceHz = 2000.0;
        constexpr double presenceDb = 6.0;
        constexpr double ratio = 2.0;
        constexpr double mostDb = 6.0;
        constexpr double quietDb = -40.0;
        constexpr double silentDb = -55.0;
        constexpr int windowMs = 5;
        constexpr double attackMs = 1.0;
        constexpr double releaseMs = 15.0;
        constexpr int reachMs = 15;
        constexpr double noiseGlideMs = 5.0;
        constexpr int rampMs = 10;
        const double ln10 = std::log (10.0);

        using Span = std::array<std::int64_t, 2>;

        int frames (double rate, int milliseconds) { return static_cast<int> (rate) * milliseconds / 1000; }

        /** How loud each hiss may be next to its vowel, in dB. */
        std::optional<double> hissLimit (Ph ph)
        {
            switch (ph)
            {
                case Ph::S: case Ph::SH: case Ph::Z: case Ph::ZH: case Ph::CH: case Ph::JH:
                    return -6.0;
                case Ph::F: case Ph::TH: case Ph::V: case Ph::DH:
                    return -10.0;
                default:
                    return std::nullopt;
            }
        }

        /**
         * How much of the voice is noise, sample after sample, from the excitation
         * of the phoneme there: all of a p, t or k, wherever its burst falls, and
         * none in a rest.
         */
        class NoiseShare
        {
        public:
            NoiseShare (const TimedPhones& phones, std::int64_t origin, double rate)
            {
                for (const auto& p : phones)
                    for (const auto& part : excitation::parts (p.ph, static_cast<double> (p.start - origin), static_cast<double> (p.end - origin), rate))
                        parts.push_back (part);
            }

            double at (int i)
            {
                while (k < parts.size() && parts[k].end <= i)
                    ++k;
                if (k >= parts.size())
                    return 0.0;
                const auto& part = parts[k];
                return i >= part.start ? part.noise : 0.0;
            }

        private:
            std::vector<excitation::Part> parts;
            std::size_t k = 0;
        };

        /** 1 inside the spans, 0 between them, with a ramp across every edge; asked for one sample after the other. */
        class Gate
        {
        public:
            Gate (const std::vector<Span>& s, double rate) : spans (s), ramp (frames (rate, rampMs)) {}

            float at (int i)
            {
                while (k < spans.size() && spans[k][1] + ramp / 2 <= i)
                    ++k;
                if (k == spans.size())
                    return 0.0f;
                const auto [a, b] = spans[k];
                const float up = static_cast<float> (i - (a - ramp / 2)) / static_cast<float> (ramp);
                const float down = static_cast<float> (b + ramp / 2 - i) / static_cast<float> (ramp);
                return std::clamp (std::min (up, down), 0.0f, 1.0f);
            }

        private:
            const std::vector<Span>& spans;
            int ramp;
            std::size_t k = 0;
        };

        /**
         * The power of the voice around one sample after the other: the mean square
         * over a short window centred on it, followed with a fast attack and a
         * slower release. It reads ahead of the sample it is asked for and keeps what
         * it read, so the samples behind may change meanwhile.
         */
        class Envelope
        {
        public:
            Envelope (const std::vector<float>& samples, double rate)
                : x (samples),
                  n (frames (rate, windowMs)),
                  window (static_cast<std::size_t> (n), 0.0),
                  attack (std::exp (-1000.0 / (attackMs * rate))),
                  release (std::exp (-1000.0 / (releaseMs * rate)))
            {
                for (int j = 0; j < std::min (n / 2, static_cast<int> (x.size())); ++j)
                    add (j);
            }

            double next (int i)
            {
                add (i + n / 2);
                const double p = std::max (0.0, sum) / n;
                const double k = p > power ? attack : release;
                power = k * power + (1 - k) * p;
                return power;
            }

        private:
            void add (int j)
            {
                const double v = j < static_cast<int> (x.size()) ? static_cast<double> (x[static_cast<std::size_t> (j)]) * x[static_cast<std::size_t> (j)] : 0.0;
                auto& slot = window[static_cast<std::size_t> (j % n)];
                sum += v - slot;
                slot = v;
            }

            const std::vector<float>& x;
            int n;
            std::vector<double> window;
            double attack, release;
            double sum = 0.0;
            double power = 0.0;
        };

        /** Where phonemes sound, in samples, a little wider, joined where the rest between them is shorter than a ramp. */
        std::vector<Span> spans (const TimedPhones& phones, std::int64_t origin, int n, double rate)
        {
            const std::int64_t reach = frames (rate, reachMs);
            const std::int64_t ramp = frames (rate, rampMs);
            auto sorted = phones;
            std::stable_sort (sorted.begin(), sorted.end(), [] (const TimedPhone& a, const TimedPhone& b) { return a.start < b.start; });
            std::vector<Span> out;
            for (const auto& p : sorted)
            {
                const auto a = std::clamp<std::int64_t> (p.start - origin - reach, 0, n);
                const auto b = std::clamp<std::int64_t> (p.end - origin + reach, a, n);
                if (! out.empty() && a <= out.back()[1] + ramp)
                    out.back()[1] = std::max (out.back()[1], b);
                else
                    out.push_back ({ a, b });
            }
            return out;
        }

        /**
         * The RMS of the loudest 10 ms between samples [from] and [to] of [x], of
         * the part above [above] Hz if it is given: the hiss of a consonant, not
         * the end of the vowel that may ring on into it.
         */
        double peak (const std::vector<float>& x, std::int64_t from, std::int64_t to, double rate, double above = 0.0)
        {
            const auto size = static_cast<std::int64_t> (x.size());
            const auto a = static_cast<int> (std::clamp<std::int64_t> (from, 0, size));
            const auto b = static_cast<int> (std::clamp<std::int64_t> (to, a, size));
            if (b <= a)
                return 0.0;
            std::vector<double> v (static_cast<std::size_t> (b - a));
            if (above > 0)
            {
                /* the band under [above], settled over the 5 ms before, taken off */
                auto lowPass = Biquad::lowPass (above, 0.7071, rate);
                for (int i = std::max (0, a - static_cast<int> (rate) / 200); i < a; ++i)
                    lowPass.process (x[static_cast<std::size_t> (i)]);
                for (int i = a; i < b; ++i)
                    v[static_cast<std::size_t> (i - a)] = x[static_cast<std::size_t> (i)] - lowPass.process (x[static_cast<std::size_t> (i)]);
            }
            else
                for (int i = a; i < b; ++i)
                    v[static_cast<std::size_t> (i - a)] = x[static_cast<std::size_t> (i)];
            const int n = std::min (static_cast<int> (rate) / 100, static_cast<int> (v.size()));
            double sum = 0.0;
            for (int i = 0; i < n; ++i)
                sum += v[static_cast<std::size_t> (i)] * v[static_cast<std::size_t> (i)];
            double best = sum;
            for (int i = n; i < static_cast<int> (v.size()); ++i)
            {
                sum += v[static_cast<std::size_t> (i)] * v[static_cast<std::size_t> (i)] - v[static_cast<std::size_t> (i - n)] * v[static_cast<std::size_t> (i - n)];
                best = std::max (best, sum);
            }
            return std::sqrt (std::max (0.0, best) / n);
        }

        /** Brings the hiss of every s and its kind down above the split to its level under its vowel. */
        void deEss (std::vector<float>& x, std::int64_t origin, const TimedPhones& phones, double rate)
        {
            std::map<int, const TimedPhone*> vowels;
            for (const auto& p : phones)
                if (p.vowel)
                    vowels[p.syllable] = &p;
            std::vector<Span> cuts;
            std::vector<double> amounts;
            for (const auto& p : phones)
            {
                const auto most = hissLimit (p.ph);
                if (! most)
                    continue;
                const auto vowel = vowels.find (p.syllable);
                if (vowel == vowels.end())
                    continue;
                const double hiss = peak (x, p.start - origin, p.end - origin, rate, splitHz);
                const double voice = peak (x, vowel->second->start - origin, vowel->second->end - origin, rate);
                if (hiss <= 0 || voice <= 0)
                    continue;
                const double over = 20 * std::log10 (hiss / voice) - *most;
                if (over <= 0)
                    continue;
                cuts.push_back ({ p.start - origin, p.end - origin });
                amounts.push_back (std::min (over, mostCutDb));
            }
            if (cuts.empty())
                return;
            auto lowPass = Biquad::lowPass (splitHz, 0.7071, rate);
            const int ramp = frames (rate, deEssRampMs);
            std::size_t k = 0;
            for (int i = 0; i < static_cast<int> (x.size()); ++i)
            {
                auto& sample = x[static_cast<std::size_t> (i)];
                const double low = lowPass.process (sample);
                while (k < cuts.size() && cuts[k][1] + ramp <= i)
                    ++k;
                if (k == cuts.size())
                    continue;
                const auto [a, b] = cuts[k];
                const double share = static_cast<double> (std::min (i - (a - ramp), b + ramp - i)) / ramp;
                if (share <= 0)
                    continue;
                const double gain = std::exp (-amounts[k] * std::min (share, 1.0) * ln10 / 20);
                sample = static_cast<float> (low + (sample - low) * gain);
            }
        }

        float loudest (const std::vector<float>& x, int from, int to)
        {
            float m = 0.0f;
            for (int i = from; i < to; ++i)
                m = std::max (m, std::abs (x[static_cast<std::size_t> (i)]));
            return m;
        }
    }

    void clarity::apply (std::vector<float>& x, std::int64_t origin, const TimedPhones& phones, double rate)
    {
        if (phones.empty() || x.empty())
            return;
        const int size = static_cast<int> (x.size());
        const double glide = std::exp (-1000.0 / (noiseGlideMs * rate));
        /* a glide looks ahead by its own time, so it is half way where the noise starts */
        const int ahead = static_cast<int> (noiseGlideMs * rate / 1000);

        /* the presence lift is for the voice: the noise of a consonant keeps its own colour and level */
        auto highPass = Biquad::highPass (lowCutHz, 0.7071, rate);
        auto shelf = Biquad::highShelf (presenceHz, presenceDb, rate);
        NoiseShare colour (phones, origin, rate);
        double plain = 0.0;
        for (int i = 0; i < size; ++i)
        {
            auto& sample = x[static_cast<std::size_t> (i)];
            const double cut = highPass.process (sample);
            const double bright = shelf.process (cut);
            plain = glide * plain + (1 - glide) * std::min (1.0, 2 * colour.at (i + ahead));
            sample = static_cast<float> (bright + (cut - bright) * plain);
        }

        const auto voiced = spans (phones, origin, size, rate);
        double top = 0.0;
        {
            Envelope probe (x, rate);
            Gate probeGate (voiced, rate);
            for (int i = 0; i < size; ++i)
            {
                const double power = probe.next (i);
                if (probeGate.at (i) > 0.0f)
                    top = std::max (top, power);
            }
        }
        if (top <= 0)
            return;
        Envelope envelope (x, rate);
        Gate gate (voiced, rate);
        NoiseShare noise (phones, origin, rate);
        double share = 0.0;
        for (int i = 0; i < size; ++i)
        {
            const double power = envelope.next (i);
            /* a sound that is half noise, as v and z, is not lifted either: its hiss would come up with it */
            share = glide * share + (1 - glide) * std::min (1.0, 2 * noise.at (i + ahead));
            const float open = gate.at (i);
            if (open <= 0.0f)
                continue;
            const double db = 10 * std::log10 (power / top + 1e-30);
            double gain = std::min (db * (1 / ratio - 1), mostDb);
            /* what is near silence (a stop's closure, the very end of a tail) is not lifted to the level of a consonant */
            if (db < quietDb)
                gain *= std::clamp ((db - silentDb) / (quietDb - silentDb), 0.0, 1.0);
            x[static_cast<std::size_t> (i)] *= static_cast<float> (std::exp (gain * open * (1 - share) * ln10 / 20));
        }
        deEss (x, origin, phones, rate);
    }

    std::int64_t onsets::latency (const std::vector<float>& x, std::int64_t origin, const TimedPhones& phones, double rate)
    {
        constexpr float share = 0.1f;
        const int before = frames (rate, 10);
        const int after = frames (rate, 50);
        const int size = static_cast<int> (x.size());
        std::vector<int> late;
        for (const auto& p : phones)
        {
            if (! p.vowel)
                continue;
            const auto at = static_cast<int> (p.start - origin);
            if (at - before < 0 || at + after > size)
                continue;
            const float top = loudest (x, at, at + after);
            if (top <= 0.0f || loudest (x, at - before, at) > top * share)
                continue;
            int i = at;
            while (std::abs (x[static_cast<std::size_t> (i)]) < top * share)
                ++i;
            late.push_back (i - at);
        }
        if (late.size() < 2)
            return 0;
        std::sort (late.begin(), late.end());
        return std::min (late[late.size() / 2], frames (rate, 20));
    }
}
