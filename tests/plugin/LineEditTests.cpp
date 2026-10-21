#include <PluginProcessor.h>

#include "engine/LineEdit.h"
#include "engine/SongState.h"

#include <catch2/catch_test_macros.hpp>

/* The STEPS page's edits, how a line keeps them, and what the renderer makes of them. */

namespace
{
    /** A line of four syllables: one in the pickup, then on steps 1, 3 and 5. */
    rv::LineTake fourSyllables()
    {
        rv::LineTake take;
        take.bars = 1;
        take.slotsPerBar = 16;
        int index = 0;
        for (const int slot : { -1, 0, 2, 4 })
        {
            rv::TakeSyllable s;
            s.text = "s" + std::to_string (index);
            s.slot = slot;
            s.syllable = index++;
            take.syllables.push_back (s);
        }
        return take;
    }

    void runMessageLoop (int milliseconds) { juce::MessageManager::getInstance()->runDispatchLoopUntil (milliseconds); }

    std::shared_ptr<const rv::LineScore> renderedScore (PluginProcessor& plugin, std::uint64_t after = 0)
    {
        for (int waited = 0; waited < 10'000; waited += 50)
        {
            runMessageLoop (50);
            const auto score = plugin.score();
            if (score != nullptr && ! plugin.rendering() && score->generation > after)
                return score;
        }
        return nullptr;
    }
}

TEST_CASE ("a moved syllable locks its line and stays between its neighbours", "[steps]")
{
    const auto take = fourSyllables();
    const rv::SongLine edits { "line" };

    const auto moved = lineEdit::move (edits, take, 2, 3);
    REQUIRE (moved.has_value());
    CHECK (moved->locks == std::map<int, int> { { 0, -1 }, { 1, 0 }, { 2, 3 }, { 3, 4 } });
    CHECK (moved->bars == 1);

    CHECK_FALSE (lineEdit::move (edits, take, 2, 4).has_value());
    CHECK_FALSE (lineEdit::move (edits, take, 2, 0).has_value());
    CHECK_FALSE (lineEdit::move (edits, take, 7, 8).has_value());
    CHECK (lineEdit::room (edits, take, -1) == std::pair { -lineEdit::pickupSteps, -1 });
    CHECK (lineEdit::room (edits, take, 4) == std::pair { 3, 15 });
    CHECK (lineEdit::move (edits, take, -1, -4).has_value());
    CHECK_FALSE (lineEdit::move (edits, take, -1, -5).has_value());
}

TEST_CASE ("a second move before the render lands starts from the first", "[steps]")
{
    const auto take = fourSyllables();
    const auto once = lineEdit::move (rv::SongLine { "line" }, take, 2, 3);
    REQUIRE (once.has_value());
    CHECK (lineEdit::syllableOn (*once, take, 3) == 2);
    CHECK (lineEdit::syllableOn (*once, take, 2) == -1);
    const auto twice = lineEdit::move (*once, take, 3, 1);
    REQUIRE (twice.has_value());
    CHECK (twice->locks.at (2) == 1);
}

TEST_CASE ("notes stay within two octaves, stutters go round, bars and flow place the line again", "[steps]")
{
    rv::SongLine edits { "line" };
    edits = lineEdit::shiftNote (edits, 1, 30);
    CHECK (edits.notes.at (1) == 24);
    edits = lineEdit::shiftNote (edits, 1, -26);
    CHECK (edits.notes.at (1) == -2);
    edits = lineEdit::shiftNote (edits, 1, 0);
    CHECK (edits.notes.empty());

    std::vector<int> repeats;
    for (int i = 0; i < 4; ++i)
    {
        edits = lineEdit::cycleStutter (edits, 2);
        repeats.push_back (edits.stutters.contains (2) ? edits.stutters.at (2) : 0);
    }
    CHECK (repeats == std::vector { 2, 4, 8, 0 });

    edits.locks = { { 0, 1 } };
    edits = lineEdit::setBars (edits, 6);
    CHECK (edits.bars == 4);
    CHECK (edits.locks.empty());
    edits.locks = { { 0, 1 } };
    edits = lineEdit::setFlow (edits, "boombap");
    CHECK (edits.flow == "boombap");
    CHECK (edits.locks.empty());
    CHECK_FALSE (edits.bars.has_value());
}

TEST_CASE ("a line keeps its edits while its text stays, wherever it moves", "[steps]")
{
    auto state = songState::createDefault();
    state.setProperty (songState::ids::lyrics, "one two three\nfour five six", nullptr);
    songState::matchLines (state);
    rv::SongLine edits { "four five six" };
    edits.stutters[1] = 4;
    edits.notes[0] = 3;
    songState::setLineEdits (state, 1, edits);

    state.setProperty (songState::ids::lyrics, "a new first line\none two three\n\nfour five six", nullptr);
    songState::matchLines (state);
    CHECK (songState::lineEdits (state, 2).stutters == std::map<int, int> { { 1, 4 } });
    CHECK (songState::lineEdits (state, 1).stutters.empty());
    const auto request = songState::toRequest (state, 120.0, 48'000.0);
    REQUIRE (request.song.lines.size() == 3);
    CHECK (request.song.lines[2].notes == std::map<int, int> { { 0, 3 } });

    state.setProperty (songState::ids::lyrics, "a new first line\none two three\n\nfour five seven", nullptr);
    songState::matchLines (state);
    CHECK (songState::lineEdits (state, 2).stutters.empty());
}

TEST_CASE ("a syllable moved into the pickup plays there, and the line still plays from its bar line", "[steps][plugin]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    const auto first = renderedScore (plugin);
    REQUIRE (first != nullptr);
    const auto& take = *first->lines[0].withPickup;
    REQUIRE (take.syllables.size() >= 3);

    /* the second syllable one step earlier, the third one step later */
    const int second = take.syllables[1].slot;
    const int third = take.syllables[2].slot;
    auto edits = songState::lineEdits (plugin.song(), 0);
    auto moved = lineEdit::move (edits, take, second, second - 1);
    REQUIRE (moved.has_value());
    moved = lineEdit::move (*moved, take, third, third + 1);
    REQUIRE (moved.has_value());
    songState::setLineEdits (plugin.song(), 0, *moved);

    const auto next = renderedScore (plugin, first->generation);
    REQUIRE (next != nullptr);
    const auto& again = *next->lines[0].withPickup;
    CHECK (again.syllables[1].slot == second - 1);
    CHECK (again.syllables[2].slot == third + 1);
    CHECK (again.bars == take.bars);
    const auto& onBar = *next->lines[0].onBar;
    CHECK (onBar.pickupSlots == 0);
    CHECK (onBar.syllables.front().slot >= 0);
    CHECK (onBar.length() > 0);
}
