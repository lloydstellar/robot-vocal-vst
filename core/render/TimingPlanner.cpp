#include "render/TimingPlanner.h"

#include <algorithm>
#include <array>
#include <numeric>

namespace rv
{
    namespace
    {
        std::int64_t sum (const std::vector<std::int64_t>& v) { return std::accumulate (v.begin(), v.end(), std::int64_t { 0 }); }

        std::vector<Ph> phs (const Phones& phones)
        {
            std::vector<Ph> out;
            for (const auto& p : phones)
                out.push_back (p.ph);
            return out;
        }
    }

    TimedPhones TimingPlanner::plan (const std::vector<Syllable>& syllables,
        const LinePlacement& placement,
        int lineStartTick,
        const Settings& settings,
        int syllableBase,
        int wordBase,
        std::int64_t lineBeforeEnds,
        std::int64_t nextLineStarts,
        const std::function<double (int)>& pitchOf) const
    {
        const int perSlot = ticks::perSlot (placement.slotsPerBar);
        const auto offset = ms (settings.offsetMs);
        const auto stepFrames = beats (placement, lineStartTick, settings);
        std::vector<std::int64_t> ends;
        for (const auto& p : placement.placed)
            ends.push_back (ticks::frame (lineStartTick + (p.slot + p.length) * static_cast<double> (perSlot), settings.bpm, rate) + offset);

        TimedPhones out;
        auto previousEnd = lineBeforeEnds;
        const auto count = placement.placed.size();
        for (std::size_t k = 0; k < count; ++k)
        {
            const auto& p = placement.placed[k];
            const auto& syllable = syllables[static_cast<std::size_t> (p.syllable)];
            const bool last = k + 1 == count;
            const bool first = k == 0;
            const auto beat = stepFrames[k];
            const auto stepEnd = [&] (int steps) {
                return ticks::frame (lineStartTick + (p.slot + steps) * static_cast<double> (perSlot), settings.bpm, rate) + offset;
            };
            auto speakEnd = std::min (beat + roundHalfUp (static_cast<double> (ends[k] - beat) * settings.gate),
                stepEnd (longestSteps (last || syllable.pause.has_value())));
            if (const auto hold = settings.holds.find (p.syllable); hold != settings.holds.end())
                speakEnd = stepEnd (std::clamp (hold->second, 1, p.length));
            std::int64_t nextStart;
            if (k + 1 < stepFrames.size())
                nextStart = stepFrames[k + 1] - ms (15.0);
            else if (nextLineStarts == endOfTime)
                nextStart = endOfTime;
            else
                nextStart = nextLineStarts - ms (10.0);
            const bool stressed = syllable.stress != Stress::none;
            const double pitch = pitchOf (p.syllable);
            const auto phone = [&] (Ph ph, std::int64_t start, std::int64_t end) {
                TimedPhone t;
                t.ph = ph;
                t.start = start;
                t.end = end;
                t.stressed = stressed;
                t.pitchHz = pitch;
                t.syllable = syllableBase + p.syllable;
                t.word = wordBase + syllable.word;
                t.lineEnd = last;
                t.lineStart = first;
                t.vowel = isVowel (ph);
                return t;
            };

            /* onset: natural lengths, run-up at most half of the previous syllable's time */
            const auto onsetPhones = syllable.onset();
            std::vector<std::int64_t> onset;
            for (const auto& o : onsetPhones)
                onset.push_back (ms (durations::inherent (o.ph, stressed)));
            const auto previousSpan = k > 0 ? beat - stepFrames[k - 1] : ms (250.0);
            const auto lead0 = lead (sum (onset), settings.feel);
            const auto runUp = sum (onset) - lead0;
            const auto runUpLimit = std::min (previousSpan / 2, previousEnd == noFrame ? endOfTime : beat - previousEnd);
            if (runUp > runUpLimit)
                onset = compress (phs (onsetPhones), onset, runUpLimit + lead0);
            const auto vowelStart = beat + lead (sum (onset), settings.feel);
            auto t = vowelStart - sum (onset);
            for (std::size_t i = 0; i < onsetPhones.size(); ++i)
            {
                out.push_back (phone (onsetPhones[i].ph, t, t + onset[i]));
                t += onset[i];
            }

            /* vowel and coda inside the gated length, never into the next syllable */
            const auto vowel = syllable.vowel().ph;
            const auto minVowel = ms (durations::minimum (vowel));
            const auto limit = std::min (std::max (speakEnd, vowelStart + minVowel), nextStart);
            const auto codaPhones = syllable.coda();
            std::vector<std::int64_t> coda;
            for (const auto& c : codaPhones)
                coda.push_back (ms (durations::inherent (c.ph, stressed)));
            if (limit - vowelStart - sum (coda) < minVowel)
                coda = compress (phs (codaPhones), coda, std::max (std::int64_t { 0 }, limit - vowelStart - minVowel));
            const auto vowelEnd = std::max (vowelStart + ms (20.0), limit - sum (coda));
            out.push_back (phone (vowel, vowelStart, vowelEnd));
            t = vowelEnd;
            for (std::size_t i = 0; i < codaPhones.size(); ++i)
            {
                out.push_back (phone (codaPhones[i].ph, t, t + coda[i]));
                t += coda[i];
            }
            previousEnd = t;
        }
        return out;
    }

    std::vector<std::int64_t> TimingPlanner::beats (const LinePlacement& placement, int lineStartTick, const Settings& settings) const
    {
        const int perSlot = ticks::perSlot (placement.slotsPerBar);
        std::vector<std::int64_t> out;
        for (const auto& p : placement.placed)
        {
            const double tick = lineStartTick + p.slot * static_cast<double> (perSlot);
            out.push_back (ticks::frame (ticks::swung (tick, settings.swing), settings.bpm, rate) + ms (settings.offsetMs));
        }
        return out;
    }

    std::int64_t TimingPlanner::lead (std::int64_t onsetFrames, double feel) const
    {
        return std::min (roundHalfUp (feel * static_cast<double> (onsetFrames)), ms (60.0));
    }

    std::vector<std::int64_t> TimingPlanner::compress (const std::vector<Ph>& phonemes, const std::vector<std::int64_t>& lengths, std::int64_t target) const
    {
        const auto total = sum (lengths);
        if (total <= target || total == 0)
            return lengths;
        std::vector<std::int64_t> minimums;
        for (auto ph : phonemes)
            minimums.push_back (ms (durations::minimum (ph)));
        const auto minTotal = sum (minimums);
        std::vector<std::int64_t> out;
        if (target <= minTotal)
        {
            const double scale = std::max (0.3, static_cast<double> (target) / static_cast<double> (minTotal));
            for (auto m : minimums)
                out.push_back (roundHalfUp (static_cast<double> (m) * scale));
            return out;
        }
        const double room = static_cast<double> (target - minTotal) / static_cast<double> (total - minTotal);
        for (std::size_t i = 0; i < lengths.size(); ++i)
            out.push_back (minimums[i] + roundHalfUp (static_cast<double> (lengths[i] - minimums[i]) * room));
        return out;
    }

    std::int64_t TimingPlanner::ms (double milliseconds) const { return roundHalfUp (milliseconds * rate / 1000.0); }

    namespace durations
    {
        namespace
        {
            struct Entry
            {
                int inherent, minimum;
            };

            /* in the order of Ph */
            constexpr std::array<Entry, phonemeCount> table { {
                { 240, 100 }, // AA
                { 230, 80 }, // AE
                { 140, 60 }, // AH
                { 240, 100 }, // AO
                { 260, 100 }, // AW
                { 250, 150 }, // AY
                { 85, 60 }, // B
                { 70, 50 }, // CH
                { 75, 50 }, // D
                { 50, 30 }, // DH
                { 150, 70 }, // EH
                { 180, 80 }, // ER
                { 190, 100 }, // EY
                { 100, 80 }, // F
                { 80, 60 }, // G
                { 80, 20 }, // HH
                { 135, 40 }, // IH
                { 155, 55 }, // IY
                { 70, 50 }, // JH
                { 80, 60 }, // K
                { 80, 40 }, // L
                { 70, 60 }, // M
                { 60, 50 }, // N
                { 95, 60 }, // NG
                { 220, 80 }, // OW
                { 280, 150 }, // OY
                { 90, 50 }, // P
                { 80, 30 }, // R
                { 105, 60 }, // S
                { 105, 80 }, // SH
                { 75, 50 }, // T
                { 90, 60 }, // TH
                { 160, 60 }, // UH
                { 210, 70 }, // UW
                { 60, 40 }, // V
                { 80, 60 }, // W
                { 80, 40 }, // Y
                { 75, 40 }, // Z
                { 70, 40 }, // ZH
            } };
        }

        double inherent (Ph ph, bool stressed)
        {
            const auto e = table[static_cast<std::size_t> (ph)];
            return isVowel (ph) && ! stressed ? e.minimum + (e.inherent - e.minimum) * 0.6 : static_cast<double> (e.inherent);
        }

        double minimum (Ph ph) { return table[static_cast<std::size_t> (ph)].minimum; }
    }
}
