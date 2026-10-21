#include "helpers/TestData.h"

#include "render/Renderer.h"
#include "score/FlowPlacer.h"
#include "voice/formant/FormantEngine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>

#include <cmath>

using namespace rv;
using Catch::Matchers::WithinAbs;

/* Renders songs with the formant engine and checks the timing and the sound; the cases of the app's RenderTest. */

namespace
{
    Song tinVoice()
    {
        Song song;
        song.id = "tin-voice";
        song.title = "Tin Voice";
        song.bpm = 124.0;
        for (const char* text : { "I am the voice of the machine", "Every word right on the beat", "Turn the dial, push the key", "Robot vocal, talk to me" })
            song.lines.push_back ({ text });
        return song;
    }

    double rms (const std::vector<float>& x, int from, int to)
    {
        const int a = std::clamp (from, 0, static_cast<int> (x.size()));
        const int b = std::clamp (to, a, static_cast<int> (x.size()));
        double sum = 0.0;
        for (int i = a; i < b; ++i)
            sum += static_cast<double> (x[static_cast<std::size_t> (i)]) * x[static_cast<std::size_t> (i)];
        return b > a ? std::sqrt (sum / (b - a)) : 0.0;
    }

    const FormantEngine& engine()
    {
        static const FormantEngine e;
        return e;
    }
}

TEST_CASE ("played once, a take starts with its pickup and ends in silence", "[render]")
{
    /* the l of "Lloyd's" runs up before step 0; played once the take keeps it in front */
    Song intro;
    intro.id = "intro";
    intro.title = "Intro";
    intro.bpm = 120.0;
    SongLine l { "Lloyd's Robot Vocal" };
    l.bars = 1;
    l.locks = { { 0, 0 }, { 1, 2 }, { 2, 4 }, { 3, 8 }, { 4, 10 } };
    intro.lines.push_back (l);
    const auto take = renderer::render (intro, arranger::arrange (intro, testData::lyrics()), engine(), 48'000);
    const auto [loop, once] = renderer::preview (take);
    const int fiveMs = 240;
    CHECK (take.origin < 0);
    CHECK (rms (loop[0], static_cast<int> (loop[0].size()) - fiveMs, static_cast<int> (loop[0].size())) > 0.05);
    CHECK (rms (once[0], static_cast<int> (once[0].size()) - fiveMs, static_cast<int> (once[0].size())) < 0.001);
    CHECK (rms (once[0], 0, static_cast<int> (-take.origin)) > 0.01);
    float peak = 0.0f;
    for (const auto* c : { &loop[0], &once[0] })
        for (auto v : *c)
            peak = std::max (peak, std::abs (v));
    CHECK_THAT (peak, WithinAbs (renderer::peakLevel, 1e-4));
}

TEST_CASE ("a line that starts with a pickup keeps its consonants and does not sound over the line before", "[render]")
{
    Song pickups;
    pickups.id = "pickups";
    pickups.title = "Pickups";
    pickups.bpm = 134.0;
    for (const char* text : { "the map cried in the poor leg", "the horse flew from the green pipe", "the sign slept on the hard boat", "the page pushed the moon that slept" })
        pickups.lines.push_back ({ text });
    const auto take = renderer::render (pickups, arranger::arrange (pickups, testData::lyrics()), engine(), 48'000);
    for (std::size_t i = 1; i < take.phones.size(); ++i)
        CHECK (take.phones[i].start >= take.phones[i - 1].end);
    int firsts = 0;
    for (const auto& p : take.phones)
        if (p.lineStart && ! p.vowel && p.syllable > 0)
        {
            ++firsts;
            CHECK_THAT ((p.end - p.start) / 48.0, WithinAbs (50.0, 0.5)); // the th of "the"
        }
    CHECK (firsts == 3);
}

TEST_CASE ("a vowel out of a rest is heard on its step", "[render]")
{
    const auto song = tinVoice();
    const auto take = renderer::render (song, arranger::arrange (song, testData::lyrics()), engine(), 48'000);
    const auto& x = take.channels[0];
    std::vector<double> starts;
    for (const auto& v : take.phones)
    {
        if (! v.vowel)
            continue;
        const auto at = static_cast<int> (v.start - take.origin);
        float top = 0.0f;
        for (int i = at; i < at + 2400; ++i)
            top = std::max (top, std::abs (x[static_cast<std::size_t> (i)]));
        bool loudBefore = false;
        for (int i = at - 480; i < at; ++i)
            loudBefore = loudBefore || std::abs (x[static_cast<std::size_t> (i)]) > top * 0.1f;
        if (loudBefore)
            continue;
        int i = at;
        while (std::abs (x[static_cast<std::size_t> (i)]) < top * 0.1f)
            ++i;
        starts.push_back ((i - at) / 48.0);
    }
    std::sort (starts.begin(), starts.end());
    REQUIRE (starts.size() >= 3);
    CHECK_THAT (starts[starts.size() / 2], WithinAbs (0.0, 0.5));
}

TEST_CASE ("every vowel starts exactly on its step", "[render]")
{
    const auto song = tinVoice();
    const auto arrangement = arranger::arrange (song, testData::lyrics());
    const auto take = renderer::render (song, arrangement, engine(), 48'000);
    std::vector<std::int64_t> vowels;
    int lastSyllable = -1;
    for (const auto& p : take.phones)
        if (p.vowel && p.syllable != lastSyllable)
        {
            vowels.push_back (p.start);
            lastSyllable = p.syllable;
        }
    std::vector<std::int64_t> beats;
    for (const auto& line : arrangement.lines)
    {
        const int perSlot = ticks::perSlot (line.placement.slotsPerBar);
        for (const auto& placed : line.placement.placed)
            beats.push_back (ticks::frame (line.startTick() + placed.slot * static_cast<double> (perSlot), song.bpm, 48'000));
    }
    CHECK (vowels == beats);
}

TEST_CASE ("the loop is a whole number of bars and every vowel sounds", "[render]")
{
    const auto song = tinVoice();
    const auto arrangement = arranger::arrange (song, testData::lyrics());
    const auto take = renderer::render (song, arrangement, engine(), 48'000);
    const auto loop = renderer::loop (take)[0];
    CHECK (static_cast<std::int64_t> (loop.size()) == ticks::loopFrames (arrangement.bars * 4, song.bpm, 48'000));
    CHECK (std::all_of (loop.begin(), loop.end(), [] (float v) { return std::isfinite (v); }));
    for (const auto& v : take.phones)
        if (v.vowel)
            CHECK (rms (take.channels[0], static_cast<int> (v.start - take.origin), static_cast<int> (v.end - take.origin)) > 0.02);
}

TEST_CASE ("every character renders the same song, the same every time", "[render]")
{
    auto song = tinVoice();
    const auto arrangement = arranger::arrange (song, testData::lyrics());
    for (const auto& voice : engine().voices())
    {
        song.voice = voice.id;
        const auto a = renderer::loop (renderer::render (song, arrangement, engine(), 48'000))[0];
        const auto b = renderer::loop (renderer::render (song, arrangement, engine(), 48'000))[0];
        INFO (voice.name);
        CHECK (a == b);
        CHECK (std::all_of (a.begin(), a.end(), [] (float v) { return v >= -1.0f && v <= 1.0f; }));
    }
}

TEST_CASE ("the timing holds at 44.1 kHz too", "[render]")
{
    const auto song = tinVoice();
    const auto arrangement = arranger::arrange (song, testData::lyrics());
    const auto take = renderer::render (song, arrangement, engine(), 44'100);
    const auto& first = arrangement.lines.front();
    const auto firstVowel = std::find_if (take.phones.begin(), take.phones.end(), [] (const TimedPhone& p) { return p.vowel; });
    REQUIRE (firstVowel != take.phones.end());
    CHECK (firstVowel->start == ticks::frame (first.startTick() + first.placement.placed.front().slot * 120.0, song.bpm, 44'100));
}

TEST_CASE ("no syllable sounds longer than two steps, three at the end of a phrase", "[render]")
{
    /* sparse flows leave long gaps; the syllables stay short in them */
    for (const std::string flow : { "countdown", "command", "halftime", "callresp", "robot8" })
        for (const char* text : { "Destroy the system", "Robot vocal, talk to me", "We are the machines of the future" })
        {
            INFO (flow << ": " << text);
            const auto syllables = testData::lyrics().line (text).syllables();
            const auto& preset = FlowPreset::byId (flow);
            const double bpm = 135.0;
            const auto placement = flowPlacer::place (syllables, preset, bpm);
            const TimingPlanner planner (48'000.0);
            const TimingPlanner::Settings settings { bpm, 0.5, 0.0, preset.gate, 0.0, {} };
            const auto phones = planner.plan (syllables, placement, 0, settings, 0, 0, noFrame, endOfTime, [] (int) { return 130.0; });
            const double stepFrames = 60.0 / bpm * 48'000.0 / (placement.slotsPerBar / 4.0);
            for (std::size_t k = 0; k < placement.placed.size(); ++k)
            {
                const auto& p = placement.placed[k];
                std::int64_t end = 0;
                for (const auto& phone : phones)
                    if (phone.syllable == p.syllable)
                        end = std::max (end, phone.end);
                const auto& syllable = syllables[static_cast<std::size_t> (p.syllable)];
                const int longest = k + 1 == placement.placed.size() || syllable.pause ? 3 : 2;
                CHECK (static_cast<double> (end) <= (p.slot + longest) * stepFrames + 1.0);
            }
        }
}
