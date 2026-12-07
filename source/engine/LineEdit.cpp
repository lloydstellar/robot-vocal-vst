#include "LineEdit.h"

#include <algorithm>
#include <cmath>

namespace lineEdit
{
    namespace
    {
        int indexOn (const std::vector<Spot>& all, int slot)
        {
            for (int i = 0; i < static_cast<int> (all.size()); ++i)
                if (all[static_cast<std::size_t> (i)].slot == slot)
                    return i;
            return -1;
        }

        /** The pairs (old, new) of the longest run of syllables both share in the same order. */
        std::vector<std::pair<int, int>> sharedRun (const std::vector<std::string>& before, const std::vector<std::string>& after)
        {
            const auto n = before.size(), m = after.size();
            /* longest[i][j]: what before[i..] and after[j..] share */
            std::vector<std::vector<int>> longest (n + 1, std::vector<int> (m + 1, 0));
            for (auto i = n; i-- > 0;)
                for (auto j = m; j-- > 0;)
                    longest[i][j] = before[i] == after[j] ? longest[i + 1][j + 1] + 1 : std::max (longest[i + 1][j], longest[i][j + 1]);
            std::vector<std::pair<int, int>> out;
            for (std::size_t i = 0, j = 0; i < n && j < m;)
            {
                if (before[i] == after[j])
                {
                    out.emplace_back (static_cast<int> (i++), static_cast<int> (j++));
                }
                else if (longest[i + 1][j] >= longest[i][j + 1])
                    ++i;
                else
                    ++j;
            }
            return out;
        }

        std::map<int, int> carried (const std::map<int, int>& map, const std::vector<int>& was)
        {
            std::map<int, int> out;
            for (int i = 0; i < static_cast<int> (was.size()); ++i)
                if (const auto found = map.find (was[static_cast<std::size_t> (i)]); found != map.end())
                    out[i] = found->second;
            return out;
        }
    }

    std::vector<Spot> spots (const rv::SongLine& edits, const rv::LineTake& take)
    {
        std::vector<Spot> out;
        if (! edits.locks.empty() && edits.locks.size() == take.syllables.size())
        {
            for (const auto& [syllable, slot] : edits.locks)
                out.push_back ({ syllable, slot });
        }
        else
        {
            for (const auto& s : take.syllables)
                out.push_back ({ s.syllable, s.slot });
        }
        std::sort (out.begin(), out.end(), [] (const Spot& a, const Spot& b) { return a.syllable < b.syllable; });
        return out;
    }

    int bars (const rv::SongLine& edits, const rv::LineTake& take) { return edits.bars.value_or (take.bars); }

    int syllableOn (const rv::SongLine& edits, const rv::LineTake& take, int slot)
    {
        const auto all = spots (edits, take);
        const int i = indexOn (all, slot);
        return i >= 0 ? all[static_cast<std::size_t> (i)].syllable : -1;
    }

    std::pair<int, int> room (const rv::SongLine& edits, const rv::LineTake& take, int slot, bool pickups)
    {
        const auto all = spots (edits, take);
        const int i = indexOn (all, slot);
        if (i < 0)
            return { slot, slot };
        const int lowest = i > 0 ? all[static_cast<std::size_t> (i - 1)].slot + 1 : (pickups ? -pickupSteps : 0);
        const int highest = i + 1 < static_cast<int> (all.size()) ? all[static_cast<std::size_t> (i + 1)].slot - 1 : bars (edits, take) * take.slotsPerBar - 1;
        return { lowest, highest };
    }

    std::optional<rv::SongLine> move (const rv::SongLine& edits, const rv::LineTake& take, int slot, int target, bool pickups)
    {
        const auto all = spots (edits, take);
        const int i = indexOn (all, slot);
        if (i < 0)
            return std::nullopt;
        const auto [lowest, highest] = room (edits, take, slot, pickups);
        if (target < lowest || target > highest)
            return std::nullopt;
        auto out = edits;
        out.bars = bars (edits, take);
        out.locks.clear();
        for (const auto& s : all)
            out.locks[s.syllable] = s.slot;
        out.locks[all[static_cast<std::size_t> (i)].syllable] = target;
        return out;
    }

    int stepsFree (const rv::SongLine& edits, const rv::LineTake& take, int syllable)
    {
        const auto all = spots (edits, take);
        for (std::size_t i = 0; i < all.size(); ++i)
            if (all[i].syllable == syllable)
            {
                const int next = i + 1 < all.size() ? all[i + 1].slot : bars (edits, take) * take.slotsPerBar;
                return std::max (1, next - all[i].slot);
            }
        return 1;
    }

    int hold (const rv::SongLine& edits, const rv::LineTake& take, int syllable)
    {
        const int free = stepsFree (edits, take, syllable);
        if (const auto set = edits.holds.find (syllable); set != edits.holds.end())
            return std::clamp (set->second, 1, free);
        bool phraseEnd = false;
        for (const auto& s : take.syllables)
            if (s.syllable == syllable)
                phraseEnd = s.phraseEnd;
        const int longest = std::min (free, rv::TimingPlanner::longestSteps (phraseEnd));
        return std::clamp (static_cast<int> (std::lround (free * take.gate)), 1, longest);
    }

    rv::SongLine setHold (rv::SongLine edits, const rv::LineTake& take, int syllable, int steps)
    {
        edits.holds[syllable] = std::clamp (steps, 1, stepsFree (edits, take, syllable));
        return edits;
    }

    rv::SongLine shiftNote (rv::SongLine edits, int syllable, int semitones)
    {
        const auto found = edits.notes.find (syllable);
        const int now = found != edits.notes.end() ? found->second : 0;
        const int next = semitones == 0 ? 0 : std::clamp (now + semitones, -24, 24);
        if (next == 0)
            edits.notes.erase (syllable);
        else
            edits.notes[syllable] = next;
        return edits;
    }

    rv::SongLine cycleStutter (rv::SongLine edits, int syllable)
    {
        const auto found = edits.stutters.find (syllable);
        const int now = found != edits.stutters.end() ? found->second : 0;
        const int next = now == 0 ? 2 : now == 2 ? 4 : now == 4 ? 8 : 0;
        if (next == 0)
            edits.stutters.erase (syllable);
        else
            edits.stutters[syllable] = next;
        return edits;
    }

    rv::SongLine setBars (rv::SongLine edits, int bars)
    {
        edits.bars = std::clamp (bars, 1, 4);
        edits.locks.clear();
        return edits;
    }

    rv::SongLine reflow (rv::SongLine edits)
    {
        edits.bars.reset();
        edits.locks.clear();
        return edits;
    }

    rv::SongLine setFlow (rv::SongLine edits, std::optional<std::string> flow)
    {
        edits.flow = std::move (flow);
        return reflow (std::move (edits));
    }

    std::vector<int> alignSyllables (const std::vector<std::string>& before, const std::vector<std::string>& after)
    {
        std::vector<int> out (after.size(), -1);
        auto run = sharedRun (before, after);
        /* the ends of the lines count as shared, so changed syllables at the start or the end pair up too */
        run.insert (run.begin(), { -1, -1 });
        run.emplace_back (static_cast<int> (before.size()), static_cast<int> (after.size()));
        for (std::size_t k = 1; k < run.size(); ++k)
        {
            const auto [oldFrom, newFrom] = run[k - 1];
            const auto [oldTo, newTo] = run[k];
            if (k + 1 < run.size())
                out[static_cast<std::size_t> (newTo)] = oldTo;
            if (oldTo - oldFrom == newTo - newFrom)
                for (int i = 1; i < newTo - newFrom; ++i)
                    out[static_cast<std::size_t> (newFrom + i)] = oldFrom + i;
        }
        return out;
    }

    int sharedSyllables (const std::vector<std::string>& before, const std::vector<std::string>& after)
    {
        return static_cast<int> (sharedRun (before, after).size());
    }

    rv::SongLine carry (const rv::SongLine& edits, const std::vector<std::string>& before, const std::vector<std::string>& after)
    {
        const auto was = alignSyllables (before, after);
        rv::SongLine out { edits.text };
        out.flow = edits.flow;
        out.bars = edits.bars;
        out.locks = carried (edits.locks, was);
        out.notes = carried (edits.notes, was);
        out.stutters = carried (edits.stutters, was);
        out.holds = carried (edits.holds, was);
        return out;
    }
}
