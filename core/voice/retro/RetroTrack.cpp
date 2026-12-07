#include "voice/retro/Retro.h"

#include "dsp/Lpc.h"
#include "score/Scale.h"

#include <algorithm>
#include <cmath>

namespace rv::retro
{
    namespace
    {
        constexpr int block = 22; // a millisecond
        constexpr double ampMs = 8.0;
        constexpr double codaMs = 32.0;
        constexpr double burstMs = 8.0;
        constexpr double pauseMs = 20.0;
        constexpr double tailMs = 25.0;

        /** A stretch of the voice with one target: a phoneme or a part of one. Times in samples at [rate]. */
        struct Element
        {
            double start, end, tran;
            Frame target;
            std::optional<Frame> endTarget;
            bool voiced;
            double f0;
            /** Where the glide in starts: the exit of the element before. */
            Frame from {};

            const Frame& exit() const { return endTarget ? *endTarget : target; }
        };

        /** The phonemes as a row of elements, and the frame at any moment. */
        class Track
        {
        public:
            Track (const Voice& v, const TimedPhones& phones, std::int64_t origin, double sampleRate, double total) : voice (v)
            {
                const double scale = rate / sampleRate;
                const auto touch = static_cast<std::int64_t> (sampleRate) / 1000;
                const auto pitch = pitches (phones);
                const auto silent = resolve (phones::silence());
                double cursor = 0.0;
                for (std::size_t i = 0; i < phones.size(); ++i)
                {
                    const auto& p = phones[i];
                    const TimedPhone* prev = i > 0 && p.start - phones[i - 1].end <= touch ? &phones[i - 1] : nullptr;
                    const TimedPhone* next = i + 1 < phones.size() && phones[i + 1].start - p.end <= touch ? &phones[i + 1] : nullptr;
                    const double start = prev != nullptr ? cursor : std::max (cursor, static_cast<double> (p.start - origin) * scale);
                    const double end = std::max (start, static_cast<double> (p.end - origin) * scale);
                    if (start > cursor)
                        add (cursor, start, elements.empty() ? 0.0 : pauseMs * ms, silent, std::nullopt, false, 0.0);
                    phone (p, prev, next, start, end, pitch[i]);
                    cursor = end;
                }
                add (cursor, std::max (total, cursor), tailMs * ms, silent, std::nullopt, false, 0.0);

                /* every element glides in from where the one before it ended; the first from its own target, silent */
                elements[0].from = elements[0].target;
                for (auto a : k::amplitudes)
                    elements[0].from[static_cast<std::size_t> (a)] = 0.0;
                for (std::size_t e = 1; e < elements.size(); ++e)
                    elements[e].from = elements[e - 1].exit();
                for (const auto& e : elements)
                    starts.push_back (e.start);
            }

            /** The settings at [t] (samples): gliding in, holding, or moving through a diphthong. */
            void frameAt (double t, Frame& out) const
            {
                const auto& e = elements[index (t)];
                const double pos = t - e.start;
                if (pos < e.tran)
                {
                    const double amp = std::min (e.tran, ampMs * ms);
                    blend (e.from, e.target, pos / e.tran, std::min (1.0, pos / amp), out);
                }
                else if (e.endTarget)
                {
                    const double u = std::clamp ((pos - e.tran) / std::max (1e-6, e.end - e.start - e.tran), 0.0, 1.0);
                    blend (e.target, *e.endTarget, u, u, out);
                }
                else
                    out = e.target;
                out[k::F0] = e.voiced ? e.f0 : 0.0;
            }

        private:
            void phone (const TimedPhone& p, const TimedPhone* prev, const TimedPhone* next, double start, double end, double f0)
            {
                const auto& spec = phones::of (p.ph, p.stressed);
                if (spec.obstruent() && prev != nullptr && phones::of (prev->ph, prev->stressed).sonorant())
                    coda (spec, start);
                switch (spec.kind)
                {
                    case Kind::stop:
                        stop (spec, next, start, end, f0);
                        break;
                    case Kind::affricate:
                        affricate (spec, start, end, f0);
                        break;
                    case Kind::aspirate:
                    {
                        /* h takes the shape of what follows it */
                        const auto shape = resolve (next != nullptr ? phones::of (next->ph, next->stressed).target : phones::neutral());
                        auto t = resolve (spec.target);
                        for (int i : { k::F1, k::F2, k::F3, k::F4, k::F5, k::B1, k::B2, k::B3 })
                            t[static_cast<std::size_t> (i)] = shape[static_cast<std::size_t> (i)];
                        add (start, end, spec.tran * ms, t, std::nullopt, false, f0);
                        break;
                    }
                    default:
                        add (start, end, spec.tran * ms, resolve (spec.target), spec.endTarget ? std::optional<Frame> (resolve (*spec.endTarget)) : std::nullopt, spec.voiced, f0);
                }
            }

            /**
             * Before an obstruent, the sonorant before it bends towards the
             * consonant's formants while it still sounds: the main cue for which
             * consonant it is. The original inserts 32 ms; here they come off the
             * end of the sonorant, so the grid's timing stays exact.
             */
            void coda (const PhoneSpec& spec, double at)
            {
                auto& last = elements.back();
                const double length = std::min (codaMs * ms, (last.end - last.start) * 0.35);
                if (length < ms)
                    return;
                auto t = last.exit();
                const auto locus = resolve (spec.target);
                for (int i : { k::F1, k::F2, k::F3, k::B1, k::B2, k::B3 })
                    t[static_cast<std::size_t> (i)] = locus[static_cast<std::size_t> (i)];
                last.end = at - length;
                last.tran = std::min (last.tran, last.end - last.start);
                const double f0 = last.f0;
                add (at - length, at, length, t, std::nullopt, true, f0);
            }

            /** A stop: closure (with a voice bar for b, d and g), a burst, then breath gliding into the next sound. */
            void stop (const PhoneSpec& spec, const TimedPhone* next, double start, double end, double f0)
            {
                const double d = end - start;
                const double burst = std::min (burstMs * ms, d * 0.2);
                const double rest = d - burst;
                double vot = std::min (spec.vot * ms, rest * spec.vot / (spec.closure + spec.vot));
                if (vot <= ms)
                    vot = 0.0;
                const double closure = rest - vot;
                const auto& bar = spec.voiced ? phones::voiceBar() : phones::silence();
                add (start, start + closure, 12 * ms, resolve (spec.target + bar), std::nullopt, spec.voiced, f0);
                add (start + closure, start + closure + burst, 2 * ms, resolve (spec.target + *spec.burst), std::nullopt, false, f0);
                if (vot > 0)
                {
                    auto breath = resolve (next != nullptr ? phones::of (next->ph, next->stressed).target : spec.target);
                    breath[k::AV] = 0.0;
                    breath[k::AF] = 0.0;
                    breath[k::AH] = spec.voiced ? 40.0 : 52.0;
                    for (int i = k::A2; i <= k::AB; ++i)
                        breath[static_cast<std::size_t> (i)] = 0.0;
                    add (start + closure + burst, end, vot, breath, std::nullopt, false, f0);
                }
            }

            /** An affricate: a stop closure released into frication. */
            void affricate (const PhoneSpec& spec, double start, double end, double f0)
            {
                const double d = end - start;
                const double burst = std::min (burstMs * ms, d * 0.2);
                const double closure = (d - burst) * spec.closure / (spec.closure + spec.fric);
                const auto& bar = spec.voiced ? phones::voiceBar() : phones::silence();
                add (start, start + closure, 12 * ms, resolve (spec.target + bar), std::nullopt, spec.voiced, f0);
                add (start + closure, start + closure + burst, 2 * ms, resolve (spec.target + *spec.burst), std::nullopt, false, f0);
                add (start + closure + burst, end, 6 * ms, resolve (spec.target), std::nullopt, spec.voiced, f0);
            }

            void add (double start, double end, double tran, const Frame& target, std::optional<Frame> endTarget, bool voiced, double f0)
            {
                if (end <= start)
                    return;
                elements.push_back ({ start, end, std::min (tran, end - start), target, std::move (endTarget), voiced, f0 });
            }

            /** A partial frame on the neutral one, with the voice's tract length, source and breath. */
            Frame resolve (const Partial& p) const
            {
                auto f = defaultFrame();
                for (std::size_t i = 0; i < f.size(); ++i)
                    if (! std::isnan (p.values[i]))
                        f[i] = p.values[i];
                const double s = voice.formantScale;
                f[k::F1] *= s * voice.f1Scale;
                for (int i = k::F2; i <= k::F5; ++i)
                    f[static_cast<std::size_t> (i)] *= s;
                f[k::FNP] *= s;
                f[k::FNZ] *= s;
                /* bandwidths follow their formants, or a small tract rings */
                for (int i = k::B1; i <= k::B3; ++i)
                    f[static_cast<std::size_t> (i)] *= s;
                f[k::OQ] = voice.openQuotient;
                if (std::isnan (p[k::TILT]))
                    f[k::TILT] = voice.tiltFc;
                if (f[k::AV] > 0 && voice.breathiness > 0)
                    f[k::AH] = std::max (f[k::AH], voice.breathiness);
                /* a whisper keeps the glottis open: breath drives the same formants instead of the voice */
                if (voice.whisper && f[k::AV] > 0)
                {
                    f[k::AH] = std::max (f[k::AH], f[k::AV] - 4);
                    f[k::AV] = 0.0;
                }
                return f;
            }

            /** The pitch of every phoneme: its own, plus the voice's melody counted from the first syllable of the line. */
            std::vector<double> pitches (const TimedPhones& phones) const
            {
                std::vector<double> out;
                if (voice.melody.empty())
                {
                    for (const auto& p : phones)
                        out.push_back (p.pitchHz);
                    return out;
                }
                int first = phones.front().syllable;
                const auto count = static_cast<int> (voice.melody.size());
                for (const auto& p : phones)
                {
                    if (p.lineStart)
                        first = p.syllable;
                    const int step = ((p.syllable - first) % count + count) % count;
                    const int interval = voice.melody[static_cast<std::size_t> (step)];
                    const double hz = p.pitchHz * std::pow (2.0, interval / 12.0);
                    /* in a key the melody moves into it; the song's own note, where the melody rests on it, stays */
                    out.push_back (interval != 0 ? scale::nearestHz (hz, p.key) : hz);
                }
                return out;
            }

            std::size_t index (double t) const
            {
                std::size_t lo = 0;
                std::size_t hi = starts.size() - 1;
                while (lo < hi)
                {
                    const auto mid = (lo + hi + 1) / 2;
                    if (starts[mid] <= t)
                        lo = mid;
                    else
                        hi = mid - 1;
                }
                return lo;
            }

            const Voice& voice;
            const double ms = rate / 1000.0;
            std::vector<Element> elements;
            std::vector<double> starts;
        };
    }

    Rendered renderTrack (const TimedPhones& phones, const Voice& voice, double sampleRate,
        const std::function<std::unique_ptr<FrameSynth> (double)>& makeSynth)
    {
        if (phones.empty())
            return {};
        const auto margin = static_cast<std::int64_t> (sampleRate) / 20;
        const auto origin = phones.front().start - margin;
        std::int64_t last = phones.front().end;
        for (const auto& p : phones)
            last = std::max (last, p.end);
        const auto length = static_cast<std::size_t> (last + margin - origin);
        const double scale = rate / sampleRate;
        std::vector<float> inner (static_cast<std::size_t> (std::ceil (static_cast<double> (length) * scale)), 0.0f);
        const Track track (voice, phones, origin, sampleRate, static_cast<double> (inner.size()));
        auto synth = makeSynth (static_cast<double> (origin) / sampleRate);
        Frame frame {};
        const auto size = static_cast<int> (inner.size());
        for (int i = 0; i < size; i += block)
        {
            const int n = std::min (block, size - i);
            track.frameAt (static_cast<double> (i + n), frame);
            synth->render (frame, inner, i, n);
        }
        auto out = resampler::convert (inner, rate, static_cast<int> (sampleRate));
        out.resize (length, 0.0f);
        return { origin, std::move (out) };
    }
}
