#include <PluginProcessor.h>

#include "engine/LiveClip.h"
#include "helpers/LiveSchema.h"

#include <catch2/catch_test_macros.hpp>

/* The song as a Live clip: a bar of silence with the first pickup, then the song as a loop. */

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

    const juce::XmlElement* find (const juce::XmlElement& root, const juce::String& tag)
    {
        if (root.hasTagName (tag))
            return &root;
        for (const auto* child : root.getChildIterator())
            if (const auto* found = find (*child, tag))
                return found;
        return nullptr;
    }

    /**
     * What Live plays from the clip, [passes] times round its loop: the notes
     * before the loop once, then those in it again every time, as the host
     * sends them a latency early. Returns the left channel as heard.
     */
    std::vector<float> play (const rv::LineScore& score, const liveClip::Layout& layout, int passes)
    {
        const double samplesPerBeat = 60.0 * score.sampleRate / score.bpm;
        const int latency = juce::roundToInt (PluginProcessor::latencySeconds * score.sampleRate);
        const double loop = layout.loopEnd - layout.loopStart;
        struct Event
        {
            double beat;
            rv::MidiNote note;
        };
        std::vector<Event> events;
        for (const auto& n : layout.notes)
            for (int pass = 0; pass < (n.start < layout.loopStart ? 1 : passes); ++pass)
            {
                events.push_back ({ n.start + pass * loop, { 0, n.key, true } });
                events.push_back ({ n.end + pass * loop, { 0, n.key, false } });
            }
        std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) {
            return a.beat < b.beat || (a.beat == b.beat && ! a.note.on && b.note.on);
        });

        rv::LinePlayer player;
        player.prepare (score.sampleRate, latency);
        player.baseKey = 36;
        const auto total = static_cast<int> ((layout.loopStart + passes * loop) * samplesPerBeat);
        std::vector<float> heard (static_cast<std::size_t> (total), 0.0f);
        std::vector<float> left (512), right (512);
        for (int at = 0; at < total; at += 512)
        {
            const double from = (at + latency) / samplesPerBeat;
            std::vector<rv::MidiNote> block;
            for (const auto& e : events)
            {
                const auto offset = static_cast<int> (std::llround ((e.beat - from) * samplesPerBeat));
                if (offset >= 0 && offset < 512)
                    block.push_back ({ offset, e.note.key, e.note.on });
            }
            rv::HostTransport t;
            t.playing = true;
            t.bpm = score.bpm;
            t.ppq = from;
            t.barStartPpq = std::floor (from / 4.0) * 4.0;
            std::fill (left.begin(), left.end(), 0.0f);
            std::fill (right.begin(), right.end(), 0.0f);
            float* out[] = { left.data(), right.data() };
            player.process (&score, t, block.data(), static_cast<int> (block.size()), out, 2, 512);
            for (int i = 0; i < 512 && at + i < total; ++i)
                heard[static_cast<std::size_t> (at + i)] = left[static_cast<std::size_t> (i)];
        }
        return heard;
    }

    /** PICKUP on and the lyrics new songs had in 0.1, whose first line has a pickup ("I"). */
    void startWithPickups (PluginProcessor& plugin)
    {
        plugin.song().setProperty (songState::ids::pickup, true, nullptr);
        plugin.song().setProperty (songState::ids::lyrics,
            "I am the voice of the machine\nEvery word right on the beat\nTurn the dial, push the key\nRobot vocal, talk to me", nullptr);
    }
}

TEST_CASE ("the Live clip starts a bar early with the first pickup and loops the song from the first bar line", "[plugin][clip]")
{
    PluginProcessor plugin;
    startWithPickups (plugin);
    plugin.prepareToPlay (48'000.0, 512);
    const auto score = renderedScore (plugin);
    REQUIRE (score != nullptr);
    const auto layout = liveClip::arrange (*score, 36);
    const auto loop = midiExport::arrange (*score, 36);
    CHECK (layout.loopStart == 4.0);
    CHECK (layout.loopEnd == 4.0 + midiExport::clipLength (loop));
    REQUIRE (layout.notes.size() == loop.size() + 1);
    /* the pickup in the bar of silence, then the loop's notes a bar later */
    CHECK (layout.notes.front().key == 36);
    CHECK (layout.notes.front().start == 3.0);
    CHECK (layout.notes.front().end == 4.0);
    for (std::size_t i = 0; i < loop.size(); ++i)
        CHECK (layout.notes[i + 1].start == loop[i].start + 4.0);

    /* the first line with its pickup on the first bar line, and again on the second time round */
    const auto heard = play (*score, layout, 2);
    const auto& take = *score->lines.front().withPickup;
    const auto& last = *score->lines.back().withPickup;
    const double samplesPerBeat = 60.0 * score->sampleRate / score->bpm;
    for (const double bar : { layout.loopStart, layout.loopEnd })
    {
        INFO ("bar line at beat " << bar);
        const auto barSample = static_cast<std::int64_t> (std::llround (bar * samplesPerBeat));
        /* the second time round, from where what rings on of the last line has died away */
        auto from = take.firstSound + 400;
        if (bar > layout.loopStart)
            from = std::max (from, last.end() - static_cast<std::int64_t> (std::llround (last.bars * 4.0 * samplesPerBeat)));
        int differ = 0;
        for (auto f = from; f < take.voiceEnd; ++f)
        {
            const auto at = static_cast<std::size_t> (barSample + f);
            if (at < heard.size() && std::abs (heard[at] - take.channels[0][static_cast<std::size_t> (f - take.origin)] * score->gain) > 1e-6f)
                ++differ;
        }
        CHECK (differ == 0);
    }
}

TEST_CASE ("without pickups every note starts on its bar line and the Live clip is the loop itself", "[plugin][clip]")
{
    PluginProcessor plugin;
    REQUIRE_FALSE (static_cast<bool> (plugin.song()[songState::ids::pickup]));
    plugin.prepareToPlay (48'000.0, 512);
    const auto score = renderedScore (plugin);
    REQUIRE (score != nullptr);
    CHECK_FALSE (score->pickups);
    for (const auto& line : score->lines)
    {
        CHECK (line.withPickup == line.onBar);
        CHECK (line.withPickup->pickupSlots == 0);
        CHECK (line.withPickup->syllables.front().slot >= 0);
    }

    const auto loop = midiExport::arrange (*score, 36);
    REQUIRE (loop.size() == score->lines.size());
    for (std::size_t i = 0; i < loop.size(); ++i)
    {
        INFO ("line " << i + 1);
        CHECK (loop[i].start == loop[i].bar);
        CHECK (loop[i].end == (i + 1 < loop.size() ? loop[i + 1].start : midiExport::clipLength (loop)));
    }
    const auto layout = liveClip::arrange (*score, 36);
    CHECK (layout.loopStart == 0.0);
    CHECK (layout.loopEnd == midiExport::clipLength (loop));
    REQUIRE (layout.notes.size() == loop.size());
    for (std::size_t i = 0; i < loop.size(); ++i)
        CHECK (layout.notes[i].start == loop[i].start);

    /* the first line on its bar line every time round (the helper's host starts a latency in, past the first note) */
    const auto heard = play (*score, layout, 3);
    const auto& take = *score->lines.front().withPickup;
    const auto& last = *score->lines.back().withPickup;
    const double samplesPerBeat = 60.0 * score->sampleRate / score->bpm;
    const double loopBeats = layout.loopEnd - layout.loopStart;
    for (const double bar : { layout.loopEnd, layout.loopEnd + loopBeats })
    {
        INFO ("bar line at beat " << bar);
        const auto barSample = static_cast<std::int64_t> (std::llround (bar * samplesPerBeat));
        const auto from = std::max (take.firstSound + 400, last.end() - static_cast<std::int64_t> (std::llround (last.bars * 4.0 * samplesPerBeat)));
        int differ = 0;
        for (auto f = from; f < take.voiceEnd; ++f)
        {
            const auto at = static_cast<std::size_t> (barSample + f);
            if (at < heard.size() && std::abs (heard[at] - take.channels[0][static_cast<std::size_t> (f - take.origin)] * score->gain) > 1e-6f)
                ++differ;
        }
        CHECK (differ == 0);
    }
}

TEST_CASE ("the Live clip is a track with the clip, its loop and notes, as Live's schema has it", "[plugin][clip]")
{
    PluginProcessor plugin;
    startWithPickups (plugin);
    plugin.prepareToPlay (48'000.0, 512);
    const auto score = renderedScore (plugin);
    REQUIRE (score != nullptr);
    const auto xml = juce::XmlDocument::parse (liveClip::toXml (liveClip::arrange (*score, 36), "Tin & Voice"));
    REQUIRE (xml != nullptr);
    const auto* clip = find (*xml, "MidiClip");
    REQUIRE (clip != nullptr);
    const auto* loop = clip->getChildByName ("Loop");
    REQUIRE (loop != nullptr);
    CHECK (loop->getChildByName ("LoopStart")->getDoubleAttribute ("Value") == 4.0);
    CHECK (loop->getChildByName ("StartRelative")->getDoubleAttribute ("Value") == -4.0);
    CHECK (clip->getChildByName ("Name")->getStringAttribute ("Value") == "Tin & Voice");
    CHECK (find (*xml, "EffectiveName")->getStringAttribute ("Value") == "Tin & Voice");
    int notes = 0;
    for (const auto* keyTrack : clip->getChildByName ("Notes")->getChildByName ("KeyTracks")->getChildIterator())
        notes += keyTrack->getChildByName ("Notes")->getNumChildElements();
    CHECK (notes == static_cast<int> (score->lines.size()) + 2);

    if (! liveSchema::file().existsAsFile())
        SKIP ("Live 12 Suite is not installed here");
    const auto schema = liveSchema::read();
    liveSchema::checkMembers (schema, *xml->getChildByName ("LiveSet"), "LiveSet");
}

TEST_CASE ("the Live clip file is gzipped XML", "[plugin][clip]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    const auto score = renderedScore (plugin);
    REQUIRE (score != nullptr);
    const auto file = liveClip::writeTemporary (*score, 36, "Test", liveClip::Format::live);
    REQUIRE (file.existsAsFile());
    CHECK (file.hasFileExtension ("alc"));
    juce::FileInputStream in (file);
    juce::GZIPDecompressorInputStream gzip (&in, false, juce::GZIPDecompressorInputStream::gzipFormat);
    CHECK (juce::XmlDocument::parse (gzip.readEntireStreamAsString()) != nullptr);
}

TEST_CASE ("other hosts get the Live clip's notes as a MIDI file, as long as the clip", "[plugin][clip]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    const auto score = renderedScore (plugin);
    REQUIRE (score != nullptr);
    const auto layout = liveClip::arrange (*score, 36);
    const auto file = liveClip::writeTemporary (*score, 36, "Test", liveClip::Format::midi);
    REQUIRE (file.existsAsFile());
    CHECK (file.hasFileExtension ("mid"));

    juce::FileInputStream in (file);
    juce::MidiFile midi;
    REQUIRE (midi.readFrom (in));
    REQUIRE (midi.getNumTracks() == 1);
    midi.convertTimestampTicksToSeconds();
    const double secondsPerBeat = 60.0 / score->bpm;
    const auto& track = *midi.getTrack (0);
    std::vector<midiExport::ClipNote> notes;
    double end = 0.0;
    for (const auto* event : track)
    {
        if (event->message.isNoteOn())
            notes.push_back ({ event->message.getNoteNumber(), event->message.getTimeStamp() / secondsPerBeat,
                event->noteOffObject->message.getTimeStamp() / secondsPerBeat });
        if (event->message.isEndOfTrackMetaEvent())
            end = event->message.getTimeStamp() / secondsPerBeat;
    }
    REQUIRE (notes.size() == layout.notes.size());
    for (std::size_t i = 0; i < notes.size(); ++i)
    {
        INFO ("note " << i);
        CHECK (notes[i].key == layout.notes[i].key);
        CHECK (std::abs (notes[i].start - layout.notes[i].start) < 1e-3);
        CHECK (std::abs (notes[i].end - layout.notes[i].end) < 1e-3);
    }
    CHECK (std::abs (end - layout.loopEnd) < 1e-3);
}

TEST_CASE ("PREVIEW plays the song on its own clock, the first line first, until the host plays", "[plugin][clip]")
{
    PluginProcessor plugin;
    plugin.prepareToPlay (48'000.0, 512);
    const auto score = renderedScore (plugin);
    REQUIRE (score != nullptr);
    REQUIRE (! score->songNotes.empty());

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    float loudest = 0.0f;
    int firstLine = -1;
    plugin.setPreview (true);
    for (int block = 0; block < 200; ++block)
    {
        plugin.processBlock (buffer, midi);
        loudest = std::max (loudest, buffer.getMagnitude (0, 0, 512));
        if (firstLine < 0 && plugin.now().line >= 0)
            firstLine = plugin.now().line;
    }
    CHECK (loudest > 0.01f);
    CHECK (firstLine == 0);

    plugin.setPreview (false);
    for (int block = 0; block < 120; ++block)
        plugin.processBlock (buffer, midi);
    CHECK (buffer.getMagnitude (0, 0, 512) == 0.0f);
}

TEST_CASE ("the clip's signature changes when its lines take other bars", "[plugin][clip]")
{
    PluginProcessor plugin;
    /* a song from 0.1: only there a line takes more bars */
    plugin.song().setProperty (songState::ids::version, 1, nullptr);
    plugin.song().setProperty (songState::ids::pickup, true, nullptr);
    plugin.prepareToPlay (48'000.0, 512);
    const auto first = renderedScore (plugin);
    REQUIRE (first != nullptr);
    const auto before = liveClip::signature (*first, 36);
    CHECK (before == liveClip::signature (*first, 36));
    CHECK (before != liveClip::signature (*first, 48));

    auto edits = songState::lineEdits (plugin.song(), 0);
    edits.bars = 2;
    songState::setLineEdits (plugin.song(), 0, edits);
    std::shared_ptr<const rv::LineScore> next;
    for (int waited = 0; waited < 10'000 && next == nullptr; waited += 50)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        if (plugin.score() != first && ! plugin.rendering())
            next = plugin.score();
    }
    REQUIRE (next != nullptr);
    CHECK (liveClip::signature (*next, 36) != before);
}
