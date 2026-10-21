#include "beats/Beats.h"
#include "score/FlowPreset.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

using namespace rv;

/* The example beats under PREVIEW: their patterns, and hits on the beat. */

namespace
{
    constexpr double rate = 48'000.0;

    /** Plays [pattern] from beat 0 for [beats] beats at [bpm] in blocks of 512; the left channel. */
    std::vector<float> play (const beats::BeatPattern& pattern, double beats, double bpm, double swing)
    {
        beats::BeatPlayer player;
        player.prepare (rate);
        const double samplesPerBeat = 60.0 * rate / bpm;
        const auto total = static_cast<int> (beats * samplesPerBeat);
        std::vector<float> out (static_cast<std::size_t> (total), 0.0f);
        std::vector<float> left (512), right (512);
        for (int at = 0; at < total; at += 512)
        {
            std::fill (left.begin(), left.end(), 0.0f);
            std::fill (right.begin(), right.end(), 0.0f);
            float* channels[] = { left.data(), right.data() };
            player.process (pattern, true, at / samplesPerBeat, samplesPerBeat, swing, 1.0f, channels, 2, 512);
            for (int i = 0; i < 512 && at + i < total; ++i)
                out[static_cast<std::size_t> (at + i)] = left[static_cast<std::size_t> (i)];
        }
        return out;
    }

    /** The first sample at or after [from] that sounds. */
    int onsetAfter (const std::vector<float>& x, int from)
    {
        for (int i = from; i < static_cast<int> (x.size()); ++i)
            if (std::abs (x[static_cast<std::size_t> (i)]) > 1e-6f)
                return i;
        return -1;
    }
}

TEST_CASE ("every beat pattern has 16 steps per drum and every flow has a beat", "[beats]")
{
    for (const auto& p : beats::BeatPattern::all())
        for (const auto& track : p.tracks)
            CHECK ((track.empty() || track.size() == 16));
    for (const auto& f : FlowPreset::all())
    {
        INFO (f.id);
        CHECK (beats::BeatPattern::byId (f.beat).id == f.beat);
    }
}

TEST_CASE ("a beat hits on its steps, at the tempo it is given", "[beats]")
{
    /* the click: a rim shot on every beat */
    const auto& click = beats::BeatPattern::byId ("click");
    const auto x = play (click, 3.5, 120.0, 0.5);
    const int samplesPerBeat = 24'000;
    CHECK (onsetAfter (x, 0) == 0);
    CHECK (onsetAfter (x, 4'000) == samplesPerBeat);
    CHECK (onsetAfter (x, samplesPerBeat + 4'000) == 2 * samplesPerBeat);
}

TEST_CASE ("swing moves the second 16th of a beat", "[beats]")
{
    beats::BeatPattern offbeat { "test", "TEST", {}, 40, 240 };
    offbeat.tracks[static_cast<std::size_t> (beats::Drum::rim)] = ".x...x...x...x..";
    const auto straight = play (offbeat, 1.0, 120.0, 0.5);
    const auto swung = play (offbeat, 1.0, 120.0, 0.6);
    CHECK (onsetAfter (straight, 0) == 6'000);
    CHECK (onsetAfter (swung, 0) == 6'000 + 1'200);
}
