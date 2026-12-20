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
        constexpr double lowestShare = 0.5;                // the pitch is heard from an octave under the speaker's own note
        constexpr double highestShare = 1.68;              // to 9 semitones over it
        constexpr double minRepeat = 0.5;                  // how alike two periods are at least in a voiced frame
        constexpr double octaveShare = 0.85;               // a half or third of the period that repeats this well wins
        constexpr double maxJump = 0.25;                   // octaves a frame's pitch may be off the frames around it
        constexpr double quietShare = 0.02;                // a frame softer than this share of the line's loudest has no pitch
        constexpr double maxGain = 2.0;                    // the most the placing may lift a frame of the speech
        constexpr double glide = 0.5;                      // how far each grain's gain moves to its frame's
        constexpr double tune = 0.5;                       // the share of Kitten's own tune kept around each note
        constexpr double holdShare = 0.9;                  // a held vowel stays at this share of its loudest
        constexpr double maxHold = 4.0;                    // the most a fading vowel is lifted to hold
        constexpr int maxRise = kitten::rate / 50;         // the most of a vowel's soft start left out
        constexpr double vowelLead = 0.030;                // seconds of voice before a vowel's token that belong to it
        constexpr double vowelFloor = 0.4;                 // the share of the song's typical vowel a soft vowel is lifted to

        /** A line's pitch marks: one sample per glottal period in its voiced stretches, and the period there. */
        struct Marks
        {
            std::vector<int> at;
            std::vector<double> period;
        };

        /**
         * The pitch of a line of Kitten's speech per 10 ms frame, 0 where it is not voiced or too soft: the
         * period where the waveform repeats best, between [lowHz] and [highHz]. Of two periods that repeat
         * nearly as well the shorter wins, so a voice is not heard an octave low.
         */
        std::vector<double> track (const std::vector<float>& x, double lowHz, double highHz)
        {
            const int n = static_cast<int> (x.size());
            const int minLag = static_cast<int> (std::floor (kitten::rate / highHz));
            const int maxLag = static_cast<int> (std::ceil (kitten::rate / lowHz));
            const int width = std::max (2 * maxLag, 2 * frameSamples);
            std::vector<double> hz (static_cast<std::size_t> (n / frameSamples), 0.0), level (hz.size(), 0.0);
            const auto at = [&] (int i) { return static_cast<double> (x[static_cast<std::size_t> (i)]); };
            std::vector<double> alike (static_cast<std::size_t> (maxLag + 2), 0.0);
            for (std::size_t f = 0; f < hz.size(); ++f)
            {
                const int a = std::clamp (static_cast<int> (f) * frameSamples + frameSamples / 2 - width / 2, 0, std::max (0, n - width - maxLag - 1));
                if (a + width + maxLag + 1 > n)
                    break;
                double e0 = 0.0, e1 = 0.0;
                for (int t = a; t < a + width; ++t)
                    e0 += at (t) * at (t);
                for (int t = a + minLag; t < a + minLag + width; ++t)
                    e1 += at (t) * at (t);
                level[f] = std::sqrt (e0 / width);
                int lag = minLag;
                for (int l = minLag; l <= maxLag + 1; ++l)
                {
                    double r = 0.0;
                    for (int t = a; t < a + width; ++t)
                        r += at (t) * at (t + l);
                    alike[static_cast<std::size_t> (l)] = e0 > 0.0 && e1 > 0.0 ? r / std::sqrt (e0 * e1) : 0.0;
                    if (l <= maxLag && alike[static_cast<std::size_t> (l)] > alike[static_cast<std::size_t> (lag)])
                        lag = l;
                    e1 += at (a + l + width) * at (a + l + width) - at (a + l) * at (a + l);
                }
                const double best = alike[static_cast<std::size_t> (lag)];
                if (best < minRepeat)
                    continue;
                /* a third or a half of that period that repeats nearly as well is the voice's own */
                for (const int part : { 3, 2 })
                {
                    const int around = lag / part, reach = std::max (2, around / 20);
                    int found = -1;
                    for (int l = std::max (minLag, around - reach); l <= std::min (maxLag, around + reach); ++l)
                        if (alike[static_cast<std::size_t> (l)] >= octaveShare * best && (found < 0 || alike[static_cast<std::size_t> (l)] > alike[static_cast<std::size_t> (found)]))
                            found = l;
                    if (found >= 0)
                    {
                        lag = found;
                        break;
                    }
                }
                const double l = alike[static_cast<std::size_t> (std::max (minLag, lag - 1))], c = alike[static_cast<std::size_t> (lag)], r = alike[static_cast<std::size_t> (lag + 1)];
                const double bend = l - 2.0 * c + r;
                hz[f] = kitten::rate / (lag + (bend < 0.0 ? std::clamp (0.5 * (l - r) / bend, -0.5, 0.5) : 0.0));
            }
            /* too soft to tell: under this share of the line's loudest */
            const double loudest = level.empty() ? 0.0 : *std::max_element (level.begin(), level.end());
            for (std::size_t f = 0; f < hz.size(); ++f)
                if (level[f] < quietShare * loudest)
                    hz[f] = 0.0;
            /* a frame far off the voiced frames around it heard something else in the speech: it takes their pitch */
            auto smooth = hz;
            for (std::size_t f = 0; f < hz.size(); ++f)
            {
                if (hz[f] <= 0.0)
                    continue;
                std::vector<double> near;
                for (std::size_t g = f >= 2 ? f - 2 : 0; g <= std::min (hz.size() - 1, f + 2); ++g)
                    if (hz[g] > 0.0)
                        near.push_back (hz[g]);
                const double middle = kitten::signal::median (near);
                if (std::abs (std::log2 (hz[f] / middle)) > maxJump)
                    smooth[f] = middle;
            }
            return smooth;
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

        /** The pitch marks of a line with pitch [hz] per frame: the first of a voiced stretch on the loudest
            peak under [peakBandHz] in its first period, each next one period on where the waveform looks most
            like the last period's, so every grain is cut at the same point of its period, also where a vowel fades. */
        Marks marks (const std::vector<float>& samples, const std::vector<double>& hz)
        {
            Marks m;
            const std::vector<double> x (samples.begin(), samples.end());
            if (x.empty())
                return m;
            const auto low = kitten::signal::filtfilt (kitten::signal::butter (2, kitten::signal::Band::lowPass, peakBandHz, 0.0, kitten::rate), x);
            const int n = static_cast<int> (low.size());
            const auto frames = static_cast<int> (hz.size());
            for (int f = 0; f < frames;)
            {
                if (hz[static_cast<std::size_t> (f)] <= 0.0)
                {
                    ++f;
                    continue;
                }
                int g = f;
                while (g < frames && hz[static_cast<std::size_t> (g)] > 0.0)
                    ++g;
                const int end = std::min (n, g * frameSamples);
                const auto periodAt = [&] (int sample) {
                    return kitten::rate / hz[static_cast<std::size_t> (std::clamp (sample / frameSamples, f, g - 1))];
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
                        if (const double l = likeness (samples, mark, c, p); l > alike)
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
            { "concierge", "CONCIERGE", "A humanoid robot, a clear female voice: a neural voice (Kitten TTS) put on the beat and on the song's note", 1, 56 },
            { "captain", "CAPTAIN", "A humanoid robot, a deep male voice, the one SPELLER II starts from: a neural voice (Kitten TTS) put on the beat and on the song's note", 2, 46 },
            { "courier", "COURIER", "A humanoid robot, a male voice: a neural voice (Kitten TTS) put on the beat and on the song's note", 4, 52 },
            { "tutor", "TUTOR", "A humanoid robot, a softer, breathier female voice: a neural voice (Kitten TTS) put on the beat and on the song's note", 5, 56 },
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
        const auto song = kitten::place (phones, sampleRate, speaker);
        if (song.frames.empty())
            return {};

        /* the speech's own pitch, heard around the speaker's own note, and the middle of it in each line */
        const double ownHz = 440.0 * std::exp2 ((list[which].note - 69) / 12.0);
        std::vector<std::vector<double>> linePitch;
        std::vector<double> lineMiddle;
        std::vector<Marks> lineMarks;
        std::vector<std::vector<double>> lineRms;
        for (const auto& line : song.lines)
        {
            linePitch.push_back (track (line.samples, ownHz * lowestShare, ownHz * highestShare));
            std::vector<double> voiced;
            for (const double hz : linePitch.back())
                if (hz > 0.0)
                    voiced.push_back (hz);
            lineMiddle.push_back (voiced.empty() ? ownHz : kitten::signal::median (voiced));
            lineMarks.push_back (marks (line.samples, linePitch.back()));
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
        const auto pitchAt = [&] (const kitten::Placed& f) {
            const auto& p = linePitch[static_cast<std::size_t> (f.line)];
            return f.line >= 0 && f.source >= 0 && f.source < static_cast<int> (p.size()) ? p[static_cast<std::size_t> (f.source)] : 0.0;
        };
        const auto& frames = song.frames;
        /* sung period by period: where the speech has a pitch, in a voiced frame or a vowel of a syllable */
        const auto sung = [&] (const kitten::Placed& f) { return (f.voiced || f.vowel) && f.note > 0.0 && f.energy > 0 && pitchAt (f) > 0.0; };

        /* a vowel holds its loudness, as SPELLER II's does, until its last 20 ms: Kitten's own vowels swell in
           and fade, and held longer on the beat they would die away; [hold] is the level each frame keeps */
        std::vector<double> hold (frames.size(), 0.0);
        std::vector<std::pair<std::size_t, std::size_t>> runs;
        std::vector<double> peaks;
        for (std::size_t i = 0; i < frames.size();)
        {
            const auto inVowel = [&] (std::size_t j) { return frames[j].vowel && sung (frames[j]); };
            if (! inVowel (i))
            {
                ++i;
                continue;
            }
            const auto joined = [&] (std::size_t a, std::size_t b) { return frames[a].line == frames[b].line && frames[b].start <= frames[a].end + 0.5; };
            std::size_t j = i + 1;
            while (j < frames.size() && inVowel (j) && joined (j - 1, j))
                ++j;
            /* Kitten's vowel often starts a few frames before its token says: voice just before it is the vowel too */
            auto from = i;
            while (from > 0 && sung (frames[from - 1]) && joined (from - 1, from) && frames[i].start - frames[from - 1].start <= vowelLead * sampleRate)
                --from;
            double peak = 0.0;
            for (auto q = from; q < j; ++q)
                peak = std::max (peak, rmsAt (frames[q]));
            runs.emplace_back (from, j);
            peaks.push_back (peak);
            i = j;
        }
        /* a vowel Kitten says much softer than the others is brought up towards them */
        const double softest = peaks.empty() ? 0.0 : vowelFloor * kitten::signal::median (peaks);
        for (std::size_t r = 0; r < runs.size(); ++r)
        {
            const auto [from, to] = runs[r];
            const double end = frames[to - 1].end - 0.020 * sampleRate;
            for (auto q = from; q < to; ++q)
                if (frames[q].end <= end + 0.5)
                    hold[q] = std::max (holdShare * peaks[r], softest);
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
        std::vector<bool> spoken (song.lines.size(), false);
        for (std::size_t fi = 0; fi < frames.size(); ++fi)
        {
            const auto& f = frames[fi];
            /* breath Kitten takes before a line's first vowel is left out, however short */
            const bool breath = f.line >= 0 && ! spoken[static_cast<std::size_t> (f.line)] && f.vowel && ! f.voiced;
            if (f.line >= 0 && f.voiced)
                spoken[static_cast<std::size_t> (f.line)] = true;
            if (f.line < 0 || f.energy == 0 || f.source < 0 || breath)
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
            /* a held vowel still follows where the placing made it softer: its start out of silence, its ring into a rest */
            const auto held = [&] (double rms) { return (rms > 0.0 ? std::clamp (hold[fi] / rms, 1.0, maxHold) : 1.0) * std::min (1.0, placed); };
            const double target = hold[fi] > 0.0 ? held (rmsAt (f)) : placed;
            const bool voiced = sung (f) && ! m.at.empty();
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
                    /* on the syllable's note, with half of Kitten's own tune around it */
                    const double cents = std::clamp (std::log2 (pitchAt (f) / lineMiddle[static_cast<std::size_t> (f.line)]), -0.5, 0.5);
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

        std::vector<float> speech (out.size());
        std::transform (out.begin(), out.end(), speech.begin(), [] (double v) { return static_cast<float> (v); });
        return { song.origin, resampler::convert (speech, kitten::rate, static_cast<int> (std::lround (sampleRate))) };
    }
}
