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

TEST_CASE ("the audio starts with the MIDI clip and holds each line's take on its bar", "[plugin][export]")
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
    CHECK (audio.getNumSamples() >= static_cast<int> (midiExport::clipLength (clip) * samplesPerBeat));

    /* nothing before the first line's pickup */
    const auto& first = *score->lines[0].withPickup;
    const auto firstBar = static_cast<std::int64_t> (std::llround ((clip[0].start + 1.0) * samplesPerBeat));
    CHECK (audio.getMagnitude (0, 0, static_cast<int> (firstBar + first.firstSound - 1)) == 0.0f);

    /* every line plays the take with its pickup, sample for sample, from its first sound to the end of its first bar */
    for (std::size_t i = 0; i < clip.size(); ++i)
    {
        INFO ("line " << i + 1);
        const auto& take = *score->lines[i].withPickup;
        const auto bar = static_cast<std::int64_t> (std::llround ((clip[i].start + 1.0) * samplesPerBeat));
        const auto end = std::min<std::int64_t> (take.voiceEnd, static_cast<std::int64_t> (samplesPerBeat * 4.0) - 1);
        int differ = 0;
        for (auto f = take.firstSound + 400; f < end; ++f)
        {
            const auto expected = take.channels[0][static_cast<std::size_t> (f - take.origin)] * score->gain;
            if (std::abs (audio.getSample (0, static_cast<int> (bar + f)) - expected) > 1e-6f)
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
    for (std::size_t line = 0; line < clip.size(); ++line)
    {
        const auto& t = *score->lines[line].withPickup;
        const auto bar = static_cast<int> (std::llround ((clip[line].start + 1.0) * samplesPerBeat));
        for (const auto& s : t.syllables)
        {
            INFO ("line " << line + 1 << " syllable " << s.text << " on slot " << s.slot);
            CHECK (audio.getRMSLevel (0, bar + static_cast<int> (s.vowelStart), 480) > 1e-3f);
        }
    }
}
