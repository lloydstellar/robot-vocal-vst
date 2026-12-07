#include <PluginProcessor.h>

#include "engine/LineEdit.h"
#include "engine/SongState.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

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
            s.phraseEnd = slot == 4;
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
    /* without pickups the first syllable goes no earlier than the bar line */
    CHECK (lineEdit::room (edits, take, -1, false) == std::pair { 0, -1 });
    CHECK_FALSE (lineEdit::move (edits, take, -1, -2, false).has_value());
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

TEST_CASE ("the syllables of a changed line pair up with the ones it had", "[steps]")
{
    const std::vector<std::string> was { "a", "b", "c", "d" };
    CHECK (lineEdit::alignSyllables (was, { "a", "b", "x", "c", "d" }) == std::vector { 0, 1, -1, 2, 3 });
    CHECK (lineEdit::alignSyllables (was, { "z", "a", "b", "c", "d" }) == std::vector { -1, 0, 1, 2, 3 });
    CHECK (lineEdit::alignSyllables (was, { "a", "b", "c", "d", "e" }) == std::vector { 0, 1, 2, 3, -1 });
    CHECK (lineEdit::alignSyllables (was, { "a", "c", "d" }) == std::vector { 0, 2, 3 });
    /* changed one for one: "robot" to "robots" */
    CHECK (lineEdit::alignSyllables (was, { "a", "x", "c", "y" }) == std::vector { 0, 1, 2, 3 });
    /* one changed into two: both are new */
    CHECK (lineEdit::alignSyllables (was, { "a", "x", "y", "c", "d" }) == std::vector { 0, -1, -1, 2, 3 });
    CHECK (lineEdit::alignSyllables ({}, { "a" }) == std::vector { -1 });
    CHECK (lineEdit::alignSyllables (was, {}).empty());
    CHECK (lineEdit::sharedSyllables (was, { "d", "a", "c" }) == 2);
}

TEST_CASE ("a syllable that stays keeps its step, note, length and stutter; a new one is free", "[steps]")
{
    rv::SongLine edits { "old" };
    edits.flow = "boombap";
    edits.bars = 2;
    edits.locks = { { 0, -1 }, { 1, 0 }, { 2, 2 }, { 3, 4 } };
    edits.notes = { { 2, 5 } };
    edits.stutters = { { 3, 4 } };
    edits.holds = { { 1, 2 } };
    const auto carried = lineEdit::carry (edits, { "a", "b", "c", "d" }, { "a", "b", "new", "c", "d" });
    CHECK (carried.flow == edits.flow);
    CHECK (carried.bars == edits.bars);
    CHECK (carried.locks == std::map<int, int> { { 0, -1 }, { 1, 0 }, { 3, 2 }, { 4, 4 } });
    CHECK (carried.notes == std::map<int, int> { { 3, 5 } });
    CHECK (carried.stutters == std::map<int, int> { { 4, 4 } });
    CHECK (carried.holds == std::map<int, int> { { 1, 2 } });
}

TEST_CASE ("a word added to a line edited by hand leaves the other syllables where they were", "[steps][plugin]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    plugin.song().setProperty (songState::ids::pickup, true, nullptr);
    plugin.song().setProperty (songState::ids::flow, "boombap", nullptr);
    plugin.song().setProperty (songState::ids::lyrics, "I am the voice of the machine\nEvery word right on the beat", nullptr);
    rv::SongLine edits { "I am the voice of the machine" };
    edits.bars = 1;
    edits.locks = { { 0, -1 }, { 1, 0 }, { 2, 2 }, { 3, 4 }, { 4, 6 }, { 5, 7 }, { 6, 8 }, { 7, 12 } };
    edits.notes = { { 7, 3 } };
    songState::setLineEdits (plugin.song(), 0, edits);

    /* typed in the lyrics, a letter at a time */
    for (const auto* text : { "I am the l voice of the machine", "I am the lo voice of the machine", "I am the lou voice of the machine",
             "I am the loud voice of the machine" })
        plugin.song().setProperty (songState::ids::lyrics, juce::String (text) + "\nEvery word right on the beat", nullptr);

    const auto now = songState::lineEdits (plugin.song(), 0);
    CHECK (now.locks == std::map<int, int> { { 0, -1 }, { 1, 0 }, { 2, 2 }, { 4, 4 }, { 5, 6 }, { 6, 7 }, { 7, 8 }, { 8, 12 } });
    CHECK (now.notes == std::map<int, int> { { 8, 3 } });

    const auto score = renderedScore (plugin);
    REQUIRE (score != nullptr);
    std::vector<int> slots;
    for (const auto& s : score->lines[0].withPickup->syllables)
        slots.push_back (s.slot);
    CHECK (slots == std::vector { -1, 0, 2, 3, 4, 6, 7, 8, 12 });
}

TEST_CASE ("a line typed anew starts without edits", "[steps][plugin]")
{
    PluginProcessor plugin;
    plugin.song().setProperty (songState::ids::lyrics, "I am the voice of the machine", nullptr);
    rv::SongLine edits { "I am the voice of the machine" };
    edits.stutters = { { 3, 2 } };
    songState::setLineEdits (plugin.song(), 0, edits);
    plugin.song().setProperty (songState::ids::lyrics, "Turn the dial, push the key", nullptr);
    CHECK (songState::lineEdits (plugin.song(), 0).stutters.empty());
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

TEST_CASE ("a syllable sounds the gate's share of its steps until set by hand, never past the next one", "[steps]")
{
    auto take = fourSyllables();
    take.gate = 0.85;
    const rv::SongLine edits { "line" };
    CHECK (lineEdit::stepsFree (edits, take, 2) == 2);
    CHECK (lineEdit::stepsFree (edits, take, 3) == 12);
    CHECK (lineEdit::hold (edits, take, 2) == 2);
    /* the last syllable may sound three steps, the end of its phrase; the others two */
    CHECK (lineEdit::hold (edits, take, 3) == 3);
    CHECK (lineEdit::setHold (edits, take, 3, 40).holds.at (3) == 12);
    CHECK (lineEdit::setHold (edits, take, 3, 0).holds.at (3) == 1);
    CHECK (lineEdit::hold (lineEdit::setHold (edits, take, 3, 5), take, 3) == 5);
}

TEST_CASE ("a hold set by hand ends the syllable on that step", "[steps][plugin]")
{
    PluginProcessor plugin;
    plugin.song().setProperty (songState::ids::pickup, true, nullptr);
    plugin.prepareToPlay (48'000.0, 512);
    const auto first = renderedScore (plugin);
    REQUIRE (first != nullptr);
    const auto& take = *first->lines[0].withPickup;
    const double slotFrames = 60.0 / first->bpm * first->sampleRate * 4.0 / take.slotsPerBar;
    const auto longest = std::max_element (take.syllables.begin(), take.syllables.end(), [] (const auto& a, const auto& b) { return a.length < b.length; });
    REQUIRE (longest->length >= 3);

    auto edits = songState::lineEdits (plugin.song(), 0);
    edits = lineEdit::setHold (edits, take, longest->syllable, 1);
    songState::setLineEdits (plugin.song(), 0, edits);
    auto score = renderedScore (plugin, first->generation);
    REQUIRE (score != nullptr);
    const auto shortened = score->lines[0].withPickup->syllables[static_cast<std::size_t> (longest->syllable)];
    CHECK (shortened.end <= static_cast<std::int64_t> ((longest->slot + 1) * slotFrames) + 480);

    edits = lineEdit::setHold (edits, take, longest->syllable, longest->length);
    songState::setLineEdits (plugin.song(), 0, edits);
    score = renderedScore (plugin, score->generation);
    REQUIRE (score != nullptr);
    const auto held = score->lines[0].withPickup->syllables[static_cast<std::size_t> (longest->syllable)];
    CHECK (held.end >= static_cast<std::int64_t> ((longest->slot + longest->length - 1) * slotFrames));
    CHECK (held.end > shortened.end);
}
