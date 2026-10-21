#include "voice/formant/FormantEngine.h"

#include "voice/formant/FormantTables.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace rv
{
    using namespace formant;

    namespace
    {
        FormantCharacter character (std::string id, std::string name, std::string description, Source source)
        {
            FormantCharacter c;
            c.id = std::move (id);
            c.name = std::move (name);
            c.description = std::move (description);
            c.source = source;
            return c;
        }

        /** The synthesizer settings at any moment of a list of timed phonemes. */
        class Track
        {
        public:
            Track (const TimedPhones& p, const FormantCharacter& c, double r)
                : phones (p), character (c), rate (r), transition (c.transitionMs * r / 1000.0), scale (c.formantScale)
            {
            }

            void at (std::int64_t t, Frame& f) const
            {
                const int i = index (t);
                if (i < 0)
                {
                    silent (t, f);
                    return;
                }
                const auto& p = phones[static_cast<std::size_t> (i)];
                const auto& tgt = target (p.ph);
                const auto rate100 = static_cast<std::int64_t> (rate) / 100;
                const TimedPhone* prev = i > 0 && phones[static_cast<std::size_t> (i - 1)].end >= p.start - rate100 ? &phones[static_cast<std::size_t> (i - 1)] : nullptr;
                const TimedPhone* next = i + 1 < static_cast<int> (phones.size()) && phones[static_cast<std::size_t> (i + 1)].start <= p.end + rate100 ? &phones[static_cast<std::size_t> (i + 1)] : nullptr;
                const double dur = std::max (1.0, static_cast<double> (p.end - p.start));
                const double x = static_cast<double> (t - p.start) / dur;

                formants (p, tgt, prev, next, t, f);
                f.f0 = p.pitchHz * (character.source == Source::glottal && ! p.stressed ? 0.98 : 1.0);
                f.av = 0.0;
                f.ah = 0.0;
                f.af = 0.0;
                f.nasal = 0.0;
                f.bypass = 0.0;
                f.fricF = tgt.fricF;
                f.fricB = tgt.fricB;
                f.fricF2 = tgt.fricF2;
                f.fricMix = tgt.fricMix;
                const double gain = p.stressed ? 1.0 : 0.8;
                switch (tgt.kind)
                {
                    case Kind::vowel:
                    case Kind::diphthong:
                        f.av = gain;
                        f.ah = character.breath;
                        break;
                    case Kind::sonorant:
                        f.av = tgt.av * gain;
                        break;
                    case Kind::nasal:
                        f.av = tgt.av * gain;
                        f.nasal = 1.0;
                        break;
                    case Kind::fricative:
                        f.av = tgt.av * gain;
                        f.af = tgt.af;
                        f.bypass = tgt.bypass;
                        break;
                    case Kind::aspirate:
                        f.ah = tgt.ah;
                        break;
                    case Kind::stop:
                        stop (tgt, next, x, dur, f);
                        break;
                    case Kind::affricate:
                        if (x < 0.4)
                            f.av = tgt.av * 0.5;
                        else
                        {
                            f.av = tgt.av * gain;
                            f.af = tgt.af;
                        }
                        break;
                }
                /* soft edges where the voice starts or stops, so nothing clicks */
                const double edge = rate * 0.006;
                if (prev == nullptr)
                    f.scale (std::min (1.0, static_cast<double> (t - p.start) / edge));
                if (next == nullptr)
                    f.scale (std::min (1.0, static_cast<double> (p.end - t) / edge));
            }

        private:
            /**
             * A stop: closure (a low voice bar for b, d, g), a short burst of noise,
             * then for p, t and k breath in the shape of what follows: a vowel, or the
             * r, l, w or y of "cry", "play" and "twin", which come out without voice
             * after them.
             */
            void stop (const Target& tgt, const TimedPhone* next, double x, double dur, Frame& f) const
            {
                const double burst = std::max (0.12, rate * 0.010 / dur);
                const TimedPhone* breath = nullptr;
                if (next != nullptr && tgt.aspirated)
                {
                    const auto m = manner (next->ph);
                    if (next->vowel || m == Manner::liquid || m == Manner::glide)
                        breath = next;
                }
                const double closure = breath != nullptr ? 0.55 : 0.75;
                if (x < closure)
                {
                    f.av = tgt.av * 0.5;
                    f.f1 = 200.0 * scale;
                }
                else if (x < closure + burst)
                {
                    f.af = tgt.af;
                    f.bypass = tgt.bypass;
                }
                else if (breath != nullptr)
                {
                    f.ah = 0.55;
                    const auto& v = target (breath->ph);
                    f.f1 = v.f1 * scale;
                    f.f2 = v.f2 * scale;
                    f.f3 = v.f3 * scale;
                }
                else
                    f.av = tgt.av;
            }

            void formants (const TimedPhone& p, const Target& tgt, const TimedPhone* prev, const TimedPhone* next, std::int64_t t, Frame& f) const
            {
                double f1 = tgt.f1, f2 = tgt.f2, f3 = tgt.f3;
                if (tgt.kind == Kind::aspirate)
                {
                    /* h takes the shape of the vowel that follows */
                    const auto& v = next != nullptr ? target (next->ph) : tgt;
                    f1 = v.f1;
                    f2 = v.f2;
                    f3 = v.f3;
                }
                if (tgt.to)
                {
                    const auto [t1, t2, t3] = *tgt.to;
                    const double position = static_cast<double> (t - p.start) / static_cast<double> (std::max<std::int64_t> (1, p.end - p.start));
                    const double glide = std::clamp ((position - 0.25) / 0.65, 0.0, 1.0);
                    f1 += (t1 - f1) * glide;
                    f2 += (t2 - f2) * glide;
                    f3 += (t3 - f3) * glide;
                }
                if (transition > 0)
                {
                    const double sinceStart = static_cast<double> (t - p.start);
                    const double untilEnd = static_cast<double> (p.end - t);
                    const double tr = std::min (transition, static_cast<double> (p.end - p.start) * 0.45);
                    if (prev != nullptr && sinceStart < tr)
                    {
                        const auto b = boundary (*prev, p);
                        const double w = 0.5 + 0.5 * sinceStart / tr;
                        f1 = b[0] + (f1 - b[0]) * w;
                        f2 = b[1] + (f2 - b[1]) * w;
                        f3 = b[2] + (f3 - b[2]) * w;
                    }
                    else if (next != nullptr && untilEnd < tr)
                    {
                        const auto b = boundary (p, *next);
                        const double w = 0.5 + 0.5 * untilEnd / tr;
                        f1 = b[0] + (f1 - b[0]) * w;
                        f2 = b[1] + (f2 - b[1]) * w;
                        f3 = b[2] + (f3 - b[2]) * w;
                    }
                }
                f.f1 = f1 * scale;
                f.f2 = f2 * scale;
                f.f3 = f3 * scale;
                f.f4 = 3400.0 * scale;
                f.b1 = tgt.b1;
                f.b2 = 90.0;
                f.b3 = 150.0;
                f.b4 = 250.0;
            }

            /** Where the formants meet between two sounds; consonants pull harder than vowels. */
            static std::array<double, 3> boundary (const TimedPhone& a, const TimedPhone& b)
            {
                const auto& targetA = target (a.ph);
                const auto ta = targetA.to ? *targetA.to : std::array<double, 3> { targetA.f1, targetA.f2, targetA.f3 };
                const auto& tb = target (b.ph);
                const double w = a.vowel == b.vowel ? 0.5 : (a.vowel ? 0.65 : 0.35);
                return { ta[0] + (tb.f1 - ta[0]) * w, ta[1] + (tb.f2 - ta[1]) * w, ta[2] + (tb.f3 - ta[2]) * w };
            }

            void silent (std::int64_t t, Frame& f) const
            {
                f.av = 0.0;
                f.ah = 0.0;
                f.af = 0.0;
                f.nasal = 0.0;
                int i = index (t);
                if (i < 0)
                    i = nearest (t);
                if (i < 0 || i >= static_cast<int> (phones.size()))
                    return;
                const auto& near = phones[static_cast<std::size_t> (i)];
                const auto& tgt = target (near.ph);
                f.f0 = near.pitchHz;
                f.f1 = tgt.f1 * scale;
                f.f2 = tgt.f2 * scale;
                f.f3 = tgt.f3 * scale;
            }

            /** The phoneme sounding at [t], or -1 in a gap. */
            int index (std::int64_t t) const
            {
                int lo = 0;
                int hi = static_cast<int> (phones.size()) - 1;
                int found = -1;
                while (lo <= hi)
                {
                    const int mid = (lo + hi) / 2;
                    if (phones[static_cast<std::size_t> (mid)].start <= t)
                    {
                        found = mid;
                        lo = mid + 1;
                    }
                    else
                        hi = mid - 1;
                }
                return found >= 0 && t < phones[static_cast<std::size_t> (found)].end ? found : -1;
            }

            int nearest (std::int64_t t) const
            {
                int best = 0;
                auto dist = std::numeric_limits<std::int64_t>::max();
                for (int i = 0; i < static_cast<int> (phones.size()); ++i)
                {
                    const auto& p = phones[static_cast<std::size_t> (i)];
                    const auto d = std::min (std::abs (p.start - t), std::abs (p.end - t));
                    if (d < dist)
                    {
                        dist = d;
                        best = i;
                    }
                }
                return best;
            }

            const TimedPhones& phones;
            const FormantCharacter& character;
            double rate;
            double transition;
            double scale;
        };

        /** Sample-and-hold to [crushRate] and rounding to [bits]: the grain of an early digital voice. */
        void crush (std::vector<float>& out, double sampleRate, int crushRate, int bits)
        {
            float peak = 1e-9f;
            for (auto v : out)
                peak = std::max (peak, std::abs (v));
            const double levels = bits > 0 ? std::pow (2.0, bits - 1) : 0.0;
            const double hold = crushRate > 0 ? sampleRate / crushRate : 1.0;
            float held = 0.0f;
            double next = 0.0;
            for (std::size_t i = 0; i < out.size(); ++i)
            {
                if (static_cast<double> (i) >= next)
                {
                    held = out[i];
                    next += hold;
                }
                float v = held / peak;
                if (levels > 0)
                    v = static_cast<float> (static_cast<double> (roundHalfUp (v * levels)) / levels);
                out[i] = v * peak;
            }
        }
    }

    FormantEngine::FormantEngine()
    {
        characters.push_back (rv::character ("unit1", "UNIT ONE", "A clean synthesizer voice, steady and clear", Source::glottal));

        auto allophone = rv::character ("allophone", "ALLOPHONE", "Jumps from sound to sound like a 1970s speech chip", Source::saw);
        allophone.transitionMs = 0.0;
        allophone.stepMs = 25.0;
        allophone.crushRate = 10'000;
        allophone.crushBits = 8;
        allophone.breath = 0.0;
        allophone.note = 47;
        characters.push_back (allophone);

        auto robovox = rv::character ("robovox", "ROBOVOX", "A sung monotone with long vowels", Source::glottal);
        robovox.formantScale = 0.95;
        robovox.transitionMs = 50.0;
        robovox.note = 45;
        characters.push_back (robovox);

        auto tinman = rv::character ("tinman", "TIN MAN", "A small, bright robot", Source::pulse);
        tinman.formantScale = 1.18;
        tinman.transitionMs = 25.0;
        tinman.note = 57;
        characters.push_back (tinman);

        auto deepunit = rv::character ("deepunit", "DEEP UNIT", "A big, low machine", Source::saw);
        deepunit.formantScale = 0.82;
        deepunit.transitionMs = 40.0;
        deepunit.note = 40;
        characters.push_back (deepunit);

        for (const auto& c : characters)
            voiceList.push_back ({ id() + "/" + c.id, c.name, "FORMANT", c.description, c.note });
    }

    const FormantCharacter& FormantEngine::character (const std::string& voiceId) const
    {
        for (const auto& c : characters)
            if (id() + "/" + c.id == voiceId)
                return c;
        return characters.front();
    }

    Rendered FormantEngine::render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const
    {
        if (phones.empty())
            return {};
        const auto& c = character (voiceId);
        constexpr int frameLength = FormantSynth::frame;
        const std::int64_t margin = static_cast<std::int64_t> (sampleRate) / 20;
        const auto origin = phones.front().start - margin;
        const auto length = static_cast<int> (phones.back().end + margin - origin);
        const int frames = (length + frameLength - 1) / frameLength;
        Rendered out { origin, std::vector<float> (static_cast<std::size_t> (frames) * frameLength, 0.0f) };
        FormantSynth synth (sampleRate, c.source, seed);
        const Track track (phones, c, sampleRate);
        const int step = c.stepMs > 0 ? std::max (1, static_cast<int> (roundHalfUp (c.stepMs * sampleRate / 1000.0 / frameLength))) : 1;
        Frame a, b;
        Frame* from = &a;
        Frame* to = &b;
        track.at (origin, *from);
        for (int k = 0; k < frames; ++k)
        {
            const auto t = origin + static_cast<std::int64_t> (k) * frameLength;
            if (step == 1)
                track.at (t + frameLength, *to);
            else if (k % step == 0)
            {
                track.at (t, *from);
                *to = *from;
            }
            synth.render (*from, *to, out.samples, k * frameLength, frameLength);
            if (step == 1)
                std::swap (from, to);
        }
        if (c.crushRate > 0 || c.crushBits > 0)
            crush (out.samples, sampleRate, c.crushRate, c.crushBits);
        return out;
    }
}
