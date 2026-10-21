#include <PluginProcessor.h>

#include "engine/AudioExport.h"
#include "engine/MidiExport.h"

#include <catch2/catch_test_macros.hpp>

/* The song as audio: the MIDI clip played the way the host plays it. */

namespace
{
    std::shared_ptr<const rv::LineScore> renderedScore (PluginProcessor& plugin)
    {
        for (int waited = 0; waited < 10'000; waited += 50)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            if (plugin.score() != nullptr && ! plugin.rendering())
                return plugin.score();
        }
        return nullptr;
    }
}

TEST_CASE ("the audio is the clip as a loop, each line's take on its bar, the first line with its pickup", "[plugin][export]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    const auto score = renderedScore (plugin);
    REQUIRE (score != nullptr);
    const int latency = juce::roundToInt (PluginProcessor::latencySeconds * score->sampleRate);
    const auto audio = audioExport::render (*score, 36, latency, 1.0f);
    const double samplesPerBeat = 60.0 * score->sampleRate / score->bpm;
    const auto clip = midiExport::arrange (*score, 36);

    CHECK (audio.getNumChannels() == 2);
    const auto loop = static_cast<std::int64_t> (std::llround (midiExport::clipLength (clip) * samplesPerBeat));
    CHECK (audio.getNumSamples() == loop);

    /*
     * Every line plays its take sample for sample to the end of its first bar,
     * from where what rings on of the line before has died away; the pickup of
     * line 1 is at the end of the loop.
     */
    const auto count = score->lines.size();
    const auto takeOf = [&] (std::size_t i) -> const rv::LineTake& {
        const auto& note = clip[i];
        const bool pickup = note.start < note.bar || (i == 0 && clip.size() > count);
        return pickup ? *score->lines[i].withPickup : *score->lines[i].onBar;
    };
    for (std::size_t i = 0; i < count; ++i)
    {
        INFO ("line " << i + 1);
        const auto& take = takeOf (i);
        const auto& before = takeOf ((i + count - 1) % count);
        const auto beforeEnds = before.end() - static_cast<std::int64_t> (std::llround (before.bars * 4.0 * samplesPerBeat));
        const auto bar = static_cast<std::int64_t> (std::llround (clip[i].bar * samplesPerBeat));
        const auto end = std::min<std::int64_t> (take.voiceEnd, static_cast<std::int64_t> (samplesPerBeat * 4.0) - 1);
        int differ = 0;
        for (auto f = std::max (take.firstSound + 400, beforeEnds); f < end; ++f)
        {
            const auto expected = take.channels[0][static_cast<std::size_t> (f - take.origin)] * score->gain;
            const auto at = static_cast<int> (((bar + f) % loop + loop) % loop);
            if (std::abs (audio.getSample (0, at) - expected) > 1e-6f)
                ++differ;
        }
        CHECK (differ == 0);
    }
}

TEST_CASE ("every syllable sounds in the audio, also the ones in the last beat of a line", "[plugin][export]")
{
    PluginProcessor plugin;
    plugin.song().setProperty (songState::ids::lyrics, "Every word right on the beat\nTurn the dial", nullptr);
    plugin.prepareToPlay (48'000.0, 512);
    auto first = renderedScore (plugin);
    REQUIRE (first != nullptr);
    const auto count = static_cast<int> (first->lines[0].withPickup->syllables.size());
    REQUIRE (count >= 3);

    /* the last two syllables on steps 13 and 15, the last beat of the bar */
    auto edits = songState::lineEdits (plugin.song(), 0);
    edits.bars = 1;
    for (int i = 0; i < count; ++i)
        edits.locks[i] = i < count - 2 ? 2 * i : 12 + 2 * (i - (count - 2));
    songState::setLineEdits (plugin.song(), 0, edits);
    std::shared_ptr<const rv::LineScore> score;
    for (int waited = 0; waited < 10'000 && score == nullptr; waited += 50)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        if (plugin.score() != first && ! plugin.rendering())
            score = plugin.score();
    }
    REQUIRE (score != nullptr);
    const auto& take = *score->lines[0].withPickup;
    REQUIRE (take.syllables[static_cast<std::size_t> (count - 1)].slot == 14);

    const int latency = juce::roundToInt (PluginProcessor::latencySeconds * score->sampleRate);
    const auto audio = audioExport::render (*score, 36, latency, 1.0f);
    const double samplesPerBeat = 60.0 * score->sampleRate / score->bpm;
    const auto clip = midiExport::arrange (*score, 36);
    for (std::size_t line = 0; line < score->lines.size(); ++line)
    {
        const auto& t = *score->lines[line].withPickup;
        const auto bar = static_cast<int> (std::llround (clip[line].bar * samplesPerBeat));
        for (const auto& s : t.syllables)
        {
            INFO ("line " << line + 1 << " syllable " << s.text << " on slot " << s.slot);
            CHECK (audio.getRMSLevel (0, std::max (0, bar + static_cast<int> (s.vowelStart)), 480) > 1e-3f);
        }
    }
}
