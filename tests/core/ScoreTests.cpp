#include "helpers/TestData.h"

#include "score/FlowPlacer.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>

using namespace rv;
using Catch::Matchers::WithinAbs;

/* Musical time and the placement of syllables on the grid; the cases of the app's ScoreTest. */

namespace
{
    std::vector<int> slots (const LinePlacement& p)
    {
        std::vector<int> out;
        for (const auto& placed : p.placed)
            out.push_back (placed.slot);
        return out;
    }

    std::vector<Syllable> line (const std::string& text) { return testData::lyrics().line (text).syllables(); }
}

TEST_CASE ("frames come from the absolute tick and do not drift", "[score]")
{
    constexpr int beats = 1270;
    std::int64_t added = 0;
    for (int i = 0; i < beats; ++i)
        added += roundHalfUp (48'000 * 60.0 / 127.0);
    const auto exact = ticks::frame (beats * static_cast<double> (ticks::ppq), 127.0, 48'000);
    CHECK (exact == 28'800'000); // 1270 beats at 127 BPM are exactly 600 seconds
    CHECK (added - exact == -210); // rounded beats drift by 4.4 ms
}

TEST_CASE ("a whole number of beats gives the frame count LA2L expects", "[score]")
{
    for (double bpm = 60.0; bpm <= 200.0; bpm += 0.1)
        for (int beats : { 4, 8, 16, 32, 64 })
            REQUIRE (ticks::loopFrames (beats, bpm, 48'000) == ticks::frame (beats * static_cast<double> (ticks::ppq), bpm, 48'000));
}

TEST_CASE ("swing moves only the second and fourth 16th of a beat", "[score]")
{
    CHECK_THAT (ticks::swung (0.0, 0.6), WithinAbs (0.0, 1e-9));
    CHECK_THAT (ticks::swung (120.0, 0.6), WithinAbs (144.0, 1e-9));
    CHECK_THAT (ticks::swung (240.0, 0.6), WithinAbs (240.0, 1e-9));
    CHECK_THAT (ticks::swung (360.0, 0.6), WithinAbs (384.0, 1e-9));
}

TEST_CASE ("robot 8ths puts a line on the 8ths with the rhyme on step 13", "[score]")
{
    const auto syllables = line ("Every word right on the beat");
    const auto placement = flowPlacer::place (syllables, FlowPreset::byId ("robot8"), 124.0);
    CHECK (placement.bars == 1);
    const auto s = slots (placement);
    CHECK (s.back() == 12);
    for (std::size_t i = 0; i < syllables.size(); ++i)
        if (syllables[i].stress == Stress::primary)
            CHECK (floorMod (s[i], 2) == 0);
    CHECK (std::is_sorted (s.begin(), s.end()));
}

TEST_CASE ("a comma gets a rest and a long line takes two bars", "[score]")
{
    const auto syllables = line ("Turn the dial, push the key, robot vocal talk to me");
    const auto placement = flowPlacer::place (syllables, FlowPreset::byId ("robot8"), 120.0);
    CHECK (placement.bars == 2);
    const auto afterComma = std::find_if (placement.placed.begin(), placement.placed.end(),
        [&] (const Placed& p) { return syllables[static_cast<std::size_t> (p.syllable)].pause.has_value(); });
    REQUIRE (afterComma != placement.placed.end());
    CHECK (afterComma->length >= 3);
}

TEST_CASE ("locked syllables stay where the user put them", "[score]")
{
    const auto placement = flowPlacer::place (line ("Every word right on the beat"), FlowPreset::byId ("robot8"), 124.0, std::nullopt, { { 2, 5 } });
    CHECK (placement.placed[2].slot == 5);
    for (std::size_t i = 1; i < placement.placed.size(); ++i)
        CHECK (placement.placed[i].slot > placement.placed[i - 1].slot);
}

TEST_CASE ("new syllables in a line locked by hand go between the locked ones, which give way only where there is no room", "[score]")
{
    const auto& flow = FlowPreset::byId ("boombap");
    const auto syllables = line ("I am the loud voice of the machine");
    REQUIRE (syllables.size() == 9);
    /* the line as it was locked before "loud" (3) came in */
    const std::map<int, int> locks { { 0, -1 }, { 1, 0 }, { 2, 2 }, { 4, 4 }, { 5, 6 }, { 6, 7 }, { 7, 8 }, { 8, 12 } };
    CHECK (slots (flowPlacer::place (syllables, flow, 90.0, 1, locks)) == std::vector { -1, 0, 2, 3, 4, 6, 7, 8, 12 });

    /* three new syllables where one fits: "voice" gives way, then "the", which leaves room for all */
    const auto more = line ("I am the very loud voice of the machine");
    REQUIRE (more.size() == 11);
    const std::map<int, int> before { { 0, -1 }, { 1, 0 }, { 2, 2 }, { 6, 4 }, { 7, 6 }, { 8, 7 }, { 9, 8 }, { 10, 12 } };
    CHECK (slots (flowPlacer::place (more, flow, 90.0, 1, before)) == std::vector { -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 12 });
}

TEST_CASE ("rapid fire fills the 16ths and triplets use twelve slots", "[score]")
{
    const std::string text = "I got the rhythm in the circuit and the bass in the machine";
    const auto rapid = flowPlacer::place (line (text), FlowPreset::byId ("rapid16"), 92.0);
    int ones = 0;
    for (std::size_t i = 1; i < rapid.placed.size(); ++i)
        if (rapid.placed[i].slot - rapid.placed[i - 1].slot == 1)
            ++ones;
    CHECK (ones >= static_cast<int> (rapid.placed.size() - 1) / 2);
    const auto triplet = flowPlacer::place (line (text), FlowPreset::byId ("triplet"), 140.0);
    CHECK (triplet.slotsPerBar == 12);
    CHECK (ticks::perSlot (12) == 160);
}

TEST_CASE ("every word starts on a beat in word per beat", "[score]")
{
    const auto placement = flowPlacer::place (line ("one two three four"), FlowPreset::byId ("wordbeat"), 127.0);
    for (const auto& p : placement.placed)
        CHECK (floorMod (p.slot, 4) == 0);
}

TEST_CASE ("robot 8ths keeps to the 8ths and takes an 8th pickup", "[score]")
{
    const auto placement = flowPlacer::place (line ("I am the voice of the machine"), FlowPreset::byId ("robot8"), 120.0);
    CHECK (slots (placement) == std::vector<int> { -2, 0, 2, 4, 6, 8, 10, 12 });
    CHECK (placement.pickupSlots() == 2);
}

TEST_CASE ("electro and half-time flows keep their 16ths up to 140 BPM", "[score]")
{
    for (const auto& [flow, text] : std::vector<std::pair<std::string, std::string>> {
             { "electro332", "Computer love on the dance floor tonight" }, { "halftime", "Breaking the code of the synthesizer" } })
    {
        const auto syllables = line (text);
        const auto slow = flowPlacer::place (syllables, FlowPreset::byId (flow), 120.0);
        const auto fast = flowPlacer::place (syllables, FlowPreset::byId (flow), 140.0);
        CHECK (slow.bars == fast.bars);
        int sixteenths = 0;
        for (std::size_t i = 1; i < fast.placed.size(); ++i)
            if (fast.placed[i].slot - fast.placed[i - 1].slot == 1)
                ++sixteenths;
        CHECK (sixteenths >= 2);
    }
}

TEST_CASE ("the last word of a line can carry the rhyme", "[score]")
{
    const auto placement = flowPlacer::place (line ("Turn the dial, push the key, robot vocal talk to me"), FlowPreset::byId ("robot8"), 120.0);
    CHECK (placement.bars == 2);
    CHECK (placement.placed.back().slot == 16 + 12);
}

TEST_CASE ("a line without room for its pickup starts on the bar line", "[score]")
{
    const auto placement = flowPlacer::place (line ("I am the voice of the machine"), FlowPreset::byId ("robot8"), 120.0, std::nullopt, {}, 0);
    CHECK (placement.placed.front().slot >= 0);
    CHECK (placement.pickupSlots() == 0);
}

TEST_CASE ("the electro flows place every line between 128 and 142 BPM with time for each stressed syllable", "[score]")
{
    const std::vector<std::string> lines { "One two three four five six seven eight", "Destroy the system", "We are the machines",
        "Robot vocal, talk to me", "Electric funk on the dance floor", "Push the button, start the drum machine",
        "Bass magnetic, frequency electric", "Computer love in the city of lights", "Program the beat" };
    for (const std::string flow : { "countdown", "mantra", "backbeat", "dotted", "shuffle", "command" })
        for (const double bpm : { 128.0, 135.0, 142.0 })
            for (const auto& text : lines)
            {
                INFO (flow << " at " << bpm << ": " << text);
                const auto& preset = FlowPreset::byId (flow);
                REQUIRE (preset.id == flow);
                const auto syllables = line (text);
                const auto p = flowPlacer::place (syllables, preset, bpm);
                REQUIRE (p.cost < 1e300);
                REQUIRE (p.placed.size() == syllables.size());
                const double slotMs = 60'000.0 / bpm / (p.slotsPerBar / 4.0);
                for (std::size_t i = 0; i + 1 < p.placed.size(); ++i)
                    if (syllables[static_cast<std::size_t> (p.placed[i].syllable)].stress == Stress::primary)
                        CHECK (p.placed[i].length * slotMs >= 120.0);
            }
}
