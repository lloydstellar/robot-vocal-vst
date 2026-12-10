#include "score/FlowPlacer.h"

#include <array>
#include <cfloat>
#include <cmath>

namespace rv::flowPlacer
{
    namespace
    {
        /** P(stressed | an onset on this 16th), from the MCFlow corpus (docs/research/03, section 1). */
        constexpr std::array<double, 16> stress16 {
            0.95, 0.17, 0.73, 0.28, 0.93, 0.18, 0.71, 0.30, 0.93, 0.20, 0.62, 0.47, 0.94, 0.17, 0.76, 0.18,
        };

        /** For triplet bars: a strong first triplet of every beat. */
        constexpr std::array<double, 3> stress12 { 0.95, 0.30, 0.40 };

        constexpr double cap = 4.0;
        constexpr double inf = DBL_MAX / 4;
        constexpr double shortestUnstressedMs = 95.0;

        double stressAt (int slotsPerBar, int k)
        {
            return slotsPerBar == 12 ? stress12[static_cast<std::size_t> (k % 3)] : stress16[static_cast<std::size_t> (k)];
        }

        /** The cost of syllable [i] starting on [slot]. */
        double onset (const std::vector<Syllable>& syl, int i, int slot, const FlowPreset& preset, int bars, int rhyme)
        {
            const int s = preset.slotsPerBar();
            const int k = floorMod (slot, s);
            const int bar = floorDiv (slot, s);
            const char mark = preset.pattern (bar)[static_cast<std::size_t> (k)];
            const double p = stressAt (s, k);
            const auto& x = syl[static_cast<std::size_t> (i)];
            double c = mark == '.' ? preset.restCost : 0.0;
            if (i == 0 && slot >= s)
                c += 4.0; // a line does not leave its first bar empty
            switch (x.stress)
            {
                case Stress::primary:
                    c += std::min (cap, -std::log (p)) + ((mark == 'x' || mark == 'p') ? 0.5 : 0.0);
                    break;
                case Stress::secondary:
                    c += std::min (cap, -0.5 * std::log (p));
                    break;
                case Stress::none:
                    c += std::min (cap, -(x.function ? 0.7 : 1.0) * std::log (1 - p)) + (mark == 'X' ? 0.2 : 0.0);
                    break;
            }
            if (slot < 0)
                c += x.stress == Stress::none ? 0.3 * std::abs (slot) : 3.0;
            if (preset.wordOnBeat && x.wordStart && k % (s / 4) != 0)
                c += 2.0;
            if (i == rhyme)
            {
                const bool lastBar = bar == bars - 1;
                const auto& pattern = preset.pattern (bars - 1);
                if (mark == 'R' && lastBar)
                    c += 0.0;
                else if (mark == 'r' && lastBar)
                    c += 0.5;
                else
                {
                    int nearest = INT_MAX;
                    for (int at = 0; at < static_cast<int> (pattern.size()); ++at)
                        if (pattern[static_cast<std::size_t> (at)] == 'R')
                            nearest = std::min (nearest, std::abs (at - k));
                    if (nearest == INT_MAX)
                        nearest = 0;
                    c += 1.5 + 0.3 * nearest;
                }
                if (! lastBar)
                    c += 3.0;
            }
            return c;
        }

        /**
         * About 120 ms is where syllables stop being easy to follow (London 2012,
         * via Manabe 2019; docs/research/03). That holds for the stressed
         * syllables, the ones heard as the beat; an unstressed one ("the", "to",
         * "-ter") is said shorter and passes quicker, so its limit is lower. Under
         * the limit the cost rises over 30 ms to its full 5.0.
         */
        double tooFast (const Syllable& x, double ms, double stressedMs)
        {
            const double shortest = x.stress == Stress::none ? std::min (shortestUnstressedMs, stressedMs) : stressedMs;
            if (ms >= shortest)
                return 0.0;
            return 5.0 * std::min (1.0, (shortest - ms) / 30.0);
        }

        /** The cost of syllable [x] lasting [d] slots when the one before it lasted [pd] (0: none before). */
        double ioi (const Syllable& x, int d, int pd, double slotMs, double shortestMs)
        {
            double c = tooFast (x, d * slotMs, shortestMs);
            if (! x.wordEnd)
                c += 0.8 * std::max (0, d - 2);
            if (x.wordEnd && ! x.pause)
                c += 0.4 * std::max (0, d - 2);
            if (x.pause == Pause::comma && d < 3)
                c += 1.5;
            if (x.pause == Pause::stop && d < 4)
                c += 2.0;
            if (x.heavy() && x.pause && d == 1)
                c += 1.0;
            if (pd > 0 && d != pd && d != 2 * pd && 2 * d != pd)
                c += 0.3;
            return c;
        }

        /** Beats skipped between two onsets, unless the earlier syllable ends a phrase. */
        double lapse (const Syllable& x, int from, int to, int s)
        {
            if (x.pause)
                return 0.0;
            const int beat = s / 4;
            int count = 0;
            for (int slot = from + 1; slot < to; ++slot)
                if (floorMod (slot, beat) == 0)
                    ++count;
            return 0.6 * count;
        }

        /** Bars with fewer than two onsets: a line in a song fills its bars. */
        int sparseBars (const LinePlacement& p)
        {
            int sparse = 0;
            for (int bar = 0; bar < p.bars; ++bar)
            {
                int onsets = 0;
                for (const auto& placed : p.placed)
                    if (floorDiv (placed.slot, p.slotsPerBar) == bar)
                        ++onsets;
                if (onsets < 2)
                    ++sparse;
            }
            return sparse;
        }

        /** When nothing fits (more syllables than slots): one per slot from the downbeat. */
        LinePlacement evenly (const std::vector<Syllable>& syl, int s, int bars)
        {
            const int n = static_cast<int> (syl.size());
            LinePlacement out { std::max (bars, (n + s - 1) / s), s, {}, inf };
            for (int i = 0; i < n; ++i)
                out.placed.push_back ({ i, i, 1 });
            return out;
        }

        std::optional<LinePlacement> solve (const std::vector<Syllable>& syl,
            const FlowPreset& preset,
            double bpm,
            int bars,
            const std::map<int, int>& locks,
            int firstFreeSlot)
        {
            const int n = static_cast<int> (syl.size());
            const int s = preset.slotsPerBar();
            const double slotMs = 60'000.0 / bpm / (s / 4.0);
            int first = std::max (-preset.maxPickup, firstFreeSlot);
            /* a syllable moved deeper into the pickup than the flow itself would go */
            for (const auto& lock : locks)
                if (lock.second >= firstFreeSlot)
                    first = std::min (first, lock.second);
            const int total = bars * s;
            const int width = total - first;
            if (width < n)
                return std::nullopt;
            const int maxHold = s;
            int rhyme = n - 1;
            for (int i = n - 1; i >= 0; --i)
                if (syl[static_cast<std::size_t> (i)].stress == Stress::primary)
                {
                    rhyme = i;
                    break;
                }

            /* cost[i][j][d]: syllable i on slot first + j, the syllable before it lasted d slots (d = 0 for i = 0) */
            const auto holds = static_cast<std::size_t> (maxHold + 1);
            const auto index = [&] (int i, int j, int d) {
                return (static_cast<std::size_t> (i) * static_cast<std::size_t> (width) + static_cast<std::size_t> (j)) * holds + static_cast<std::size_t> (d);
            };
            std::vector<double> cost (static_cast<std::size_t> (n) * static_cast<std::size_t> (width) * holds, inf);
            std::vector<int> from (cost.size(), -1);

            const auto allowed = [&] (int i, int slot) {
                const auto lock = locks.find (i);
                return lock == locks.end() || lock->second == slot;
            };

            for (int j = 0; j < width; ++j)
            {
                const int slot = first + j;
                if (! allowed (0, slot))
                    continue;
                cost[index (0, j, 0)] = onset (syl, 0, slot, preset, bars, rhyme) + 0.15 * std::max (0, slot);
            }
            for (int i = 1; i < n; ++i)
            {
                const auto& before = syl[static_cast<std::size_t> (i - 1)];
                for (int j = 0; j < width; ++j)
                {
                    const int slot = first + j;
                    if (! allowed (i, slot))
                        continue;
                    const double onsetCost = onset (syl, i, slot, preset, bars, rhyme);
                    for (int d = 1; d <= std::min (maxHold, j); ++d)
                    {
                        const int pj = j - d;
                        const double lapseCost = lapse (before, first + pj, slot, s);
                        double bestPrev = inf;
                        int bestD = -1;
                        for (int pd = 0; pd <= maxHold; ++pd)
                        {
                            const double c = cost[index (i - 1, pj, pd)];
                            if (c >= inf)
                                continue;
                            const double v = c + ioi (before, d, pd, slotMs, preset.shortestMs);
                            if (v < bestPrev)
                            {
                                bestPrev = v;
                                bestD = pd;
                            }
                        }
                        if (bestD < 0)
                            continue;
                        cost[index (i, j, d)] = bestPrev + lapseCost + onsetCost;
                        from[index (i, j, d)] = bestD;
                    }
                }
            }

            int endJ = -1, endD = -1;
            double endCost = inf;
            for (int j = 0; j < width; ++j)
                for (int d = 0; d <= maxHold; ++d)
                {
                    const double c = cost[index (n - 1, j, d)];
                    if (c < endCost)
                    {
                        endCost = c;
                        endJ = j;
                        endD = d;
                    }
                }
            if (endJ < 0)
                return std::nullopt;

            std::vector<int> slots (static_cast<std::size_t> (n));
            int j = endJ;
            int d = endD;
            for (int i = n - 1; i >= 0; --i)
            {
                slots[static_cast<std::size_t> (i)] = first + j;
                if (i > 0)
                {
                    const int pd = from[index (i, j, d)];
                    j -= d;
                    d = pd;
                }
            }
            LinePlacement out { bars, s, {}, endCost };
            for (int i = 0; i < n; ++i)
            {
                const int next = i + 1 < n ? slots[static_cast<std::size_t> (i + 1)] : total;
                out.placed.push_back ({ i, slots[static_cast<std::size_t> (i)], next - slots[static_cast<std::size_t> (i)] });
            }
            return out;
        }
    }

    LinePlacement place (const std::vector<Syllable>& syllables,
        const FlowPreset& preset,
        double bpm,
        std::optional<int> bars,
        const std::map<int, int>& locks,
        int firstFreeSlot)
    {
        const int s = preset.slotsPerBar();
        if (syllables.empty())
            return { bars.value_or (1), s, {}, 0.0 };
        const int n = static_cast<int> (syllables.size());
        const int lowest = std::max (1, static_cast<int> (std::ceil (n / static_cast<double> (preset.syllablesMax))));
        const int highest = std::max (lowest, std::min (4, static_cast<int> (std::ceil (n / static_cast<double> (preset.syllablesMin)))));

        const auto placeWith = [&] (const std::map<int, int>& kept) -> std::optional<LinePlacement> {
            int lockedBars = 1;
            if (! kept.empty())
            {
                int maxSlot = INT_MIN;
                for (const auto& [syllable, slot] : kept)
                    maxSlot = std::max (maxSlot, slot);
                lockedBars = maxSlot / s + 1;
            }
            std::vector<int> candidates;
            if (bars)
                candidates.push_back (*bars);
            else
                for (int count = std::max (lowest, lockedBars); count <= std::max (highest, lockedBars); ++count)
                    candidates.push_back (count);

            std::optional<LinePlacement> best;
            double bestTotal = inf;
            for (const int count : candidates)
            {
                auto placement = solve (syllables, preset, bpm, count, kept, firstFreeSlot);
                if (! placement)
                    continue;
                const double total = placement->cost + 1.0 * (count - lowest) + (count == 3 ? 1.5 : 0.0) + 2.5 * sparseBars (*placement);
                if (total < bestTotal)
                {
                    bestTotal = total;
                    best = std::move (placement);
                }
            }
            return best;
        };

        auto best = placeWith (locks);
        /*
         * Some syllables locked and some not: a line edited by hand whose text
         * changed. When the new syllables do not fit between the ones that
         * kept their step, a locked syllable next to a free one gives way, one
         * at a time: the one that leaves the most room around the free ones
         * (the later one of two). A line locked whole stays as it always was.
         */
        if (! best && ! locks.empty() && static_cast<int> (locks.size()) < n)
        {
            auto kept = locks;
            const int firstSlot = std::max (-preset.maxPickup, firstFreeSlot);
            while (! best && ! kept.empty())
            {
                int lastBar = 1;
                for (const auto& [syllable, slot] : kept)
                    lastBar = std::max (lastBar, slot / s + 1);
                const int endSlot = bars.value_or (std::max (highest, lastBar)) * s;
                const auto isFree = [&] (int i) { return i >= 0 && i < n && ! kept.contains (i); };
                auto givesWay = kept.end();
                int mostRoom = INT_MIN;
                for (auto lock = kept.begin(); lock != kept.end(); ++lock)
                {
                    if (! isFree (lock->first - 1) && ! isFree (lock->first + 1))
                        continue;
                    /* the locks on either side of it, or the ends of the line */
                    auto before = std::pair { -1, firstSlot - 1 };
                    auto after = std::pair { n, endSlot };
                    if (lock != kept.begin())
                        before = *std::prev (lock);
                    if (std::next (lock) != kept.end())
                        after = *std::next (lock);
                    const int room = (after.second - before.second - 1) - (after.first - before.first - 1);
                    if (room >= mostRoom)
                    {
                        mostRoom = room;
                        givesWay = lock;
                    }
                }
                kept.erase (givesWay != kept.end() ? givesWay : std::prev (kept.end()));
                best = placeWith (kept);
            }
        }
        if (best)
            return *best;
        return evenly (syllables, s, bars.value_or (lowest));
    }
}
