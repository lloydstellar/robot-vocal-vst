#include "voice/kitten/Humanoid.h"

#include "dsp/Lpc.h"
#include "voice/kitten/Kitten.h"
#include "voice/kitten/KittenLine.h"
#include "voice/kitten/Signal.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace rv
{
    namespace
    {
        constexpr int frameSamples = kitten::rate / 100;   // Kitten's samples per 10 ms frame
        constexpr double peakBandHz = 1000.0;              // a run of pitch marks starts on the peak under this
        constexpr double minLikeness = 0.3;                // below this a period is not followed: the next mark is one period on
        constexpr double maxGain = 2.0;                    // the most the placing may lift a frame of the speech
        constexpr double glide = 0.5;                      // how far each grain's gain moves to its frame's
        constexpr double tune = 0.5;                       // the share of Kitten's own tune kept around each note
        constexpr double holdShare = 0.9;                  // a held vowel stays at this share of its loudest
        constexpr double maxHold = 4.0;                    // the most a fading vowel is lifted to hold
        constexpr int maxRise = kitten::rate / 50;         // the most of a vowel's soft start left out

        /** A line's pitch marks: one sample per glottal period in its voiced stretches, and the period there. */
        struct Marks
        {
            std::vector<int> at;
            std::vector<double> period;
        };

        /** [hz] moved by octaves to within half an octave of [around]: the pitch tracker sometimes hears an octave off. */
        double fold (double hz, double around)
        {
            if (hz <= 0.0 || around <= 0.0)
                return hz;
            while (hz < around / std::numbers::sqrt2)
                hz *= 2.0;
            while (hz > around * std::numbers::sqrt2)
                hz /= 2.0;
            return hz;
        }

        /** How alike [x] is one period [p] long around [a] and around [b], from -1 to 1. */
        double likeness (const std::vector<float>& x, int a, int b, int p)
        {
            const int from = -p / 2, n = static_cast<int> (x.size());
            if (std::min (a, b) + from < 0 || std::max (a, b) + from + p > n)
                return -1.0;
            double ab = 0.0, aa = 0.0, bb = 0.0;
            for (int i = from; i < from + p; ++i)
            {
                const double u = x[static_cast<std::size_t> (a + i)], v = x[static_cast<std::size_t> (b + i)];
                ab += u * v;
                aa += u * u;
                bb += v * v;
            }
            return aa > 0.0 && bb > 0.0 ? ab / std::sqrt (aa * bb) : -1.0;
        }

        /** The pitch marks of a voiced line spoken around [middleHz]: the first on the loudest peak under
            [peakBandHz] in the first period, each next one period on where the waveform looks most like the
            last period's, so every grain is cut at the same point of its period, also where a vowel fades. */
        Marks marks (const kitten::LineSpeech& s, double middleHz)
        {
            Marks m;
            const std::vector<double> x (s.samples.begin(), s.samples.end());
            if (x.empty())
                return m;
            const auto low = kitten::signal::filtfilt (kitten::signal::butter (2, kitten::signal::Band::lowPass, peakBandHz, 0.0, kitten::rate), x);
            const int n = static_cast<int> (low.size());
            const auto frames = static_cast<int> (s.voiced.size());
            for (int f = 0; f < frames;)
            {
                if (! s.voiced[static_cast<std::size_t> (f)])
                {
                    ++f;
                    continue;
                }
                int g = f;
                while (g < frames && s.voiced[static_cast<std::size_t> (g)])
                    ++g;
                const int end = std::min (n, g * frameSamples);
                const auto periodAt = [&] (int sample) {
                    const auto i = static_cast<std::size_t> (std::clamp (sample / frameSamples, f, g - 1));
                    return kitten::rate / std::clamp (fold (s.hz[i], middleHz), 60.0, 500.0);
                };
                const int from = std::min (f * frameSamples, n - 1);
                int mark = static_cast<int> (std::max_element (low.begin() + from, low.begin() + std::min (n, from + static_cast<int> (periodAt (from)))) - low.begin());
                const auto first = m.at.size();
                while (mark < end)
                {
                    m.at.push_back (mark);
                    const auto p = static_cast<int> (std::lround (periodAt (mark)));
                    const int next = mark + p, reach = p / 5;
                    int best = next;
                    double alike = minLikeness;
                    for (int c = next - reach; c <= next + reach; ++c)
                        if (const double l = likeness (s.samples, mark, c, p); l > alike)
                        {
                            alike = l;
                            best = c;
                        }
                    mark = best;
                }
                /* each grain spans the distance to its neighbours, so the grains add up to the speech again */
                for (auto i = first; i < m.at.size(); ++i)
                {
                    const int before = i > first ? m.at[i] - m.at[i - 1] : 0;
                    const int after = i + 1 < m.at.size() ? m.at[i + 1] - m.at[i] : 0;
                    m.period.push_back (before > 0 && after > 0 ? 0.5 * (before + after) : std::max (before, after) > 0 ? std::max (before, after) : periodAt (m.at[i]));
                }
                f = g;
            }
            return m;
        }

        /** The level of [x] over one period [p] around [centre]. */
        double periodRms (const std::vector<float>& x, int centre, double p)
        {
            const int half = std::max (1, static_cast<int> (p / 2.0));
            const int from = std::max (0, centre - half), to = std::min (static_cast<int> (x.size()), centre + half);
            double sum = 0.0;
            for (int i = from; i < to; ++i)
                sum += static_cast<double> (x[static_cast<std::size_t> (i)]) * x[static_cast<std::size_t> (i)];
            return to > from ? std::sqrt (sum / (to - from)) : 0.0;
        }

        /** Adds [x] around [centre], weighted by a Hann window [half] samples to either side, at [to] in [out]. */
        void grain (std::vector<double>& out, const std::vector<float>& x, double centre, double half, double to, double gain)
        {
            const int h = std::max (1, static_cast<int> (std::lround (half)));
            const auto c = static_cast<int> (std::lround (centre));
            const auto t = static_cast<int> (std::lround (to));
            for (int i = -h; i <= h; ++i)
            {
                const int from = c + i, into = t + i;
                if (from < 0 || from >= static_cast<int> (x.size()) || into < 0 || into >= static_cast<int> (out.size()))
                    continue;
                const double w = 0.5 + 0.5 * std::cos (std::numbers::pi * i / h);
                out[static_cast<std::size_t> (into)] += gain * w * x[static_cast<std::size_t> (from)];
            }
        }

        struct Voice
        {
            const char* id;
            const char* name;
            const char* description;
            int speaker, note;
        };

        /* the speaker's own pitch as the note, so a syllable on the song's note moves the voice little */
        constexpr Voice humanoids[] {
            { "operator", "OPERATOR", "A humanoid robot, a light male voice: a neural voice (Kitten TTS) put on the beat and on the song's note", 0, 53 },
            { "concierge", "CONCIERGE", "A humanoid robot, a female voice: a neural voice (Kitten TTS) put on the beat and on the song's note", 1, 56 },
            { "captain", "CAPTAIN", "A humanoid robot, a deep male voice, the one SPELLER II starts from: a neural voice (Kitten TTS) put on the beat and on the song's note", 2, 46 },
            { "navigator", "NAVIGATOR", "A humanoid robot, a female voice: a neural voice (Kitten TTS) put on the beat and on the song's note", 3, 56 },
            { "courier", "COURIER", "A humanoid robot, a male voice: a neural voice (Kitten TTS) put on the beat and on the song's note", 4, 52 },
            { "tutor", "TUTOR", "A humanoid robot, a female voice: a neural voice (Kitten TTS) put on the beat and on the song's note", 5, 56 },
            { "medic", "MEDIC", "A humanoid robot, a bright male voice: a neural voice (Kitten TTS) put on the beat and on the song's note", 6, 54 },
            { "announcer", "ANNOUNCER", "A humanoid robot, a high female voice: a neural voice (Kitten TTS) put on the beat and on the song's note", 7, 61 },
        };
    }

    HumanoidEngine::HumanoidEngine()
    {
        for (const auto& v : humanoids)
        {
            list.push_back ({ id() + "/" + v.id, v.name, "HUMANOID", v.description, v.note });
            speakers.push_back (v.speaker);
        }
    }

    Rendered HumanoidEngine::render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int) const
    {
        std::size_t which = 0;
        for (std::size_t i = 0; i < list.size(); ++i)
            if (list[i].id == voiceId)
                which = i;
        const int speaker = speakers[which];
        /* the speaker's own pitch: the marks fold the chip encoder's pitch, which hears high voices an octave low, to it */
        const double middleHz = 440.0 * std::exp2 ((list[which].note - 69) / 12.0);
        const auto song = kitten::place (phones, sampleRate, speaker);
        if (song.frames.empty())
            return {};

        std::vector<Marks> lineMarks;
        std::vector<std::vector<double>> lineRms;
        for (const auto& line : song.lines)
        {
            lineMarks.push_back (marks (line, middleHz));
            std::vector<double> rms (line.samples.size() / frameSamples);
            for (std::size_t i = 0; i < rms.size(); ++i)
            {
                double sum = 0.0;
                for (std::size_t j = i * frameSamples; j < (i + 1) * frameSamples; ++j)
                    sum += static_cast<double> (line.samples[j]) * line.samples[j];
                rms[i] = std::sqrt (sum / frameSamples);
            }
            lineRms.push_back (std::move (rms));
        }
        const auto rmsAt = [&] (const kitten::Placed& f) {
            const auto& r = lineRms[static_cast<std::size_t> (f.line)];
            return f.source < static_cast<int> (r.size()) ? r[static_cast<std::size_t> (f.source)] : 0.0;
        };
        const auto& frames = song.frames;

        /* a vowel holds its loudness, as SPELLER II's does, until its last 20 ms: Kitten's own vowels swell in
           and fade, and held longer on the beat they would die away; [hold] is the level each frame keeps */
        std::vector<double> hold (frames.size(), 0.0);
        for (std::size_t i = 0; i < frames.size();)
        {
            const auto inVowel = [&] (std::size_t j) { return frames[j].line >= 0 && frames[j].vowel && frames[j].voiced && frames[j].energy > 0; };
            if (! inVowel (i))
            {
                ++i;
                continue;
            }
            std::size_t j = i + 1;
            while (j < frames.size() && inVowel (j) && frames[j].line == frames[i].line && frames[j].start <= frames[j - 1].end + 0.5)
                ++j;
            double peak = 0.0;
            for (auto q = i; q < j; ++q)
                peak = std::max (peak, rmsAt (frames[q]));
            const double end = frames[j - 1].end - 0.020 * sampleRate;
            for (auto q = i; q < j; ++q)
                if (frames[q].end <= end + 0.5)
                    hold[q] = holdShare * peak;
            i = j;
        }
        const auto& energy = chip::Tables::tms5100().energy;
        const double toKitten = kitten::rate / sampleRate;
        double last = 0.0;
        for (const auto& f : frames)
            last = std::max (last, f.end);
        std::vector<double> out (static_cast<std::size_t> (std::ceil (last * toKitten)) + kitten::rate / 5, 0.0);

        /* every frame from its own stretch of the speech, one period at a time on the song's pitch */
        double cursor = 0.0, gain = 0.0;
        bool running = false, rising = false, fresh = false;
        int line = -1;
        std::size_t floor = 0;   // the earliest pitch mark the run may still take
        for (std::size_t fi = 0; fi < frames.size(); ++fi)
        {
            const auto& f = frames[fi];
            if (f.line < 0 || f.energy == 0 || f.source < 0)
            {
                running = false;
                continue;
            }
            if (f.line != line)
                floor = 0;
            line = f.line;
            const auto& speech = song.lines[static_cast<std::size_t> (f.line)];
            const auto& m = lineMarks[static_cast<std::size_t> (f.line)];
            const double o0 = f.start * toKitten, o1 = f.end * toKitten;
            /* elsewhere the frame follows what the placing did to its energy (a closure, a ring into a rest) */
            const double placed = f.was > 0 ? std::min (maxGain, static_cast<double> (energy[static_cast<std::size_t> (f.energy)]) / energy[static_cast<std::size_t> (f.was)]) : 1.0;
            const auto held = [&] (double rms) { return rms > 0.0 ? std::clamp (hold[fi] / rms, 1.0, maxHold) : 1.0; };
            const double target = hold[fi] > 0.0 ? held (rmsAt (f)) : placed;
            const auto sourceFrame = static_cast<std::size_t> (f.source);
            const bool voiced = f.voiced && f.target > 0.0 && f.note > 0.0 && sourceFrame < speech.voiced.size() && speech.voiced[sourceFrame] && ! m.at.empty();
            /* the gain glides from grain to grain, and a voice out of silence swells in over a few periods
               instead of starting at full strength (a click); a burst or a hiss starts at once */
            if (! running || cursor < o0)
            {
                cursor = o0;
                gain = voiced ? 0.0 : target;
                rising = voiced && hold[fi] > 0.0;
                fresh = voiced;
                floor = 0;
            }
            running = true;
            while (cursor < o1)
            {
                const double share = o1 > o0 ? (cursor - o0) / (o1 - o0) : 0.0;
                const double source = (f.source + share) * frameSamples;
                if (voiced)
                {
                    const auto next = std::lower_bound (m.at.begin(), m.at.end(), static_cast<int> (std::lround (source)));
                    auto nearest = next == m.at.end() ? next - 1 : next;
                    if (next != m.at.begin() && next != m.at.end() && source - *(next - 1) < *next - source)
                        nearest = next - 1;
                    auto i = std::max (floor, static_cast<std::size_t> (nearest - m.at.begin()));
                    /* Kitten starts a vowel out of silence very softly: up to 20 ms of it, too soft to level, give
                       way to its first full period, so the vowel is heard on its step */
                    if (rising)
                    {
                        const auto first = i;
                        while (i + 1 < m.at.size() && m.at[i + 1] - m.at[first] <= maxRise && periodRms (speech.samples, m.at[i], m.period[i]) * maxHold < hold[fi])
                            ++i;
                        rising = false;
                    }
                    floor = i;
                    const double analysed = m.period[i];
                    const int mark = m.at[i];
                    /* the first grain out of silence starts on the frame, not a period before it */
                    if (fresh)
                        cursor += analysed;
                    fresh = false;
                    /* on the syllable's note, with half of Kitten's own tune around it, an octave error folded away */
                    const double cents = std::clamp (std::log2 (fold (f.target, f.note) / f.note), -0.5, 0.5);
                    const double synthesised = kitten::rate / (f.note * std::exp2 (tune * cents));
                    /* a held vowel is levelled period by period, so its soft start comes up at once too */
                    gain += ((hold[fi] > 0.0 ? held (periodRms (speech.samples, mark, analysed)) : target) - gain) * glide;
                    grain (out, speech.samples, mark, analysed, cursor, gain * std::min (1.0, synthesised / analysed));
                    cursor += synthesised;
                }
                else
                {
                    gain += (target - gain) * glide;
                    grain (out, speech.samples, source, frameSamples / 4.0, cursor, gain);
                    cursor += frameSamples / 4.0;
                }
            }
        }

        const std::vector<float> speech (out.begin(), out.end());
        return { song.origin, resampler::convert (speech, kitten::rate, static_cast<int> (std::lround (sampleRate))) };
    }
}
