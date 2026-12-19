#include "helpers/TestData.h"

#include "play/LinePlayer.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <map>

using namespace rv;

/*
 * "Lines as notes": every line rendered on its own, and a host simulated around
 * the player, as Live drives a plugin with latency: it sends the notes of a
 * block a latency early and plays what comes back that much later.
 */

namespace
{
    constexpr double rate = 48'000.0;
    constexpr double bpm = 120.0;
    constexpr int latency = 7'200; // 150 ms
    constexpr double samplesPerBeat = 60.0 * rate / bpm;

    std::shared_ptr<LineScore> score (const std::string& lyrics, const std::string& flow = "robot8")
    {
        static const auto lyricsParser = std::make_shared<const Lyrics> (testData::lexicon());
        LineRenderer renderer (lyricsParser, VoiceRegistry::standard());
        ScoreRequest request;
        request.song.flow = flow;
        request.lyrics = lyrics;
        request.bpm = bpm;
        request.sampleRate = rate;
        auto s = renderer.render (request);
        s->generation = 1;
        return s;
    }

    struct Note
    {
        double ppq;
        int key;
        bool on;
    };

    /** Runs the host from [fromPpq] for [beats] beats; returns what is heard, indexed by timeline sample from [fromPpq]. */
    struct Host
    {
        LinePlayer player;
        int block = 512;
        bool playing = true;
        /* a loop the host reports without playing it: the song plays outside it */
        std::optional<std::pair<double, double>> loop;
        /* a newer score of the song, from the first block at or after [newerFrom] */
        const LineScore* newer = nullptr;
        double newerFrom = 0.0;

        Host() { player.prepare (rate, latency); }

        std::vector<float> run (const LineScore& s, double fromPpq, double beats, std::vector<Note> notes)
        {
            /* as hosts send them: at the same time, notes stop before notes start */
            std::sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.ppq < b.ppq || (a.ppq == b.ppq && ! a.on && b.on); });
            const auto total = static_cast<int> (beats * samplesPerBeat);
            /* what comes out [latency] samples late, so output sample i of block b is timeline sample b + i - latency */
            std::vector<float> heard (static_cast<std::size_t> (total), 0.0f);
            std::vector<float> left (static_cast<std::size_t> (block)), right (static_cast<std::size_t> (block));
            for (int at = 0; at < total + latency; at += block)
            {
                const double ppq = fromPpq + at / samplesPerBeat;
                std::vector<MidiNote> events;
                for (const auto& n : notes)
                {
                    const auto offset = static_cast<int> (std::llround ((n.ppq - ppq) * samplesPerBeat));
                    if (offset >= 0 && offset < block)
                        events.push_back ({ offset, n.key, n.on });
                }
                HostTransport t;
                t.playing = playing;
                t.ppq = ppq;
                t.bpm = bpm;
                t.barStartPpq = std::floor (ppq / 4.0) * 4.0;
                if (loop)
                {
                    t.loopStart = loop->first;
                    t.loopEnd = loop->second;
                }
                std::fill (left.begin(), left.end(), 0.0f);
                std::fill (right.begin(), right.end(), 0.0f);
                float* out[] = { left.data(), right.data() };
                const auto* now = newer != nullptr && ppq >= newerFrom ? newer : &s;
                player.process (now, t, events.data(), static_cast<int> (events.size()), out, 2, block);
                for (int i = 0; i < block; ++i)
                {
                    const int heardAt = at + i - latency;
                    if (heardAt >= 0 && heardAt < total)
                        heard[static_cast<std::size_t> (heardAt)] = left[static_cast<std::size_t> (i)];
                }
            }
            return heard;
        }
    };

    /** A note of a clip, from its start to its end in quarter notes. */
    struct Span
    {
        int key;
        double start, end;
    };

    /**
     * A host that plays a clip of [Span]s and loops from [loopStart] to
     * [loopEnd]. At the loop point it lets go of the notes that sound. One that
     * chases notes (Live) then strikes again the notes that started before the
     * loop and still sound in it; one that does not (Bitwig, as it comes) leaves
     * them out. Live and Bitwig split a block at the loop point; a host that
     * does not sends a block that runs over it, with the notes after the loop
     * point at their offsets in it.
     */
    struct LoopingHost
    {
        LinePlayer player;
        int block = 487;
        bool splitsAtLoop = true;
        bool chases = false;
        /* whether it strikes the notes that sound where play starts */
        bool chasesOnStart = false;
        double loopStart = 4.0, loopEnd = 12.0;

        LoopingHost() { player.prepare (rate, latency); }

        /** Plays from [fromPpq] for [beats] beats of time; returns what is heard, indexed by sample from the start. */
        std::vector<float> run (const LineScore& s, double fromPpq, double beats, const std::vector<Span>& clip)
        {
            const auto total = static_cast<int> (std::llround (beats * samplesPerBeat));
            std::vector<float> heard (static_cast<std::size_t> (total), 0.0f);
            std::vector<float> left (static_cast<std::size_t> (block)), right (static_cast<std::size_t> (block));
            std::vector<bool> sounding (clip.size(), false);
            constexpr double tiny = 1e-9;
            double ppq = fromPpq;
            bool wrapped = false;
            std::vector<MidiNote> atStart;
            if (chasesOnStart)
                for (std::size_t i = 0; i < clip.size(); ++i)
                    if (clip[i].start < fromPpq - tiny && clip[i].end > fromPpq + tiny)
                    {
                        atStart.push_back ({ 0, clip[i].key, true });
                        sounding[i] = true;
                    }
            for (int at = 0; at < total + latency;)
            {
                const auto untilLoopEnd = [&] { return ppq < loopEnd - tiny ? static_cast<int> (std::llround ((loopEnd - ppq) * samplesPerBeat)) : block; };
                const int frames = splitsAtLoop ? std::min (block, untilLoopEnd()) : block;
                const double blockPpq = ppq;
                std::vector<MidiNote> events;
                events.swap (atStart);
                for (int offset = 0; offset < frames;)
                {
                    if (wrapped)
                    {
                        for (std::size_t i = 0; i < clip.size(); ++i)
                            if (sounding[i])
                            {
                                events.push_back ({ offset, clip[i].key, false });
                                sounding[i] = false;
                            }
                        if (chases)
                            for (std::size_t i = 0; i < clip.size(); ++i)
                                if (clip[i].start < loopStart - tiny && clip[i].end > loopStart + tiny)
                                {
                                    events.push_back ({ offset, clip[i].key, true });
                                    sounding[i] = true;
                                }
                        wrapped = false;
                    }
                    const int n = std::min (frames - offset, untilLoopEnd());
                    const double end = ppq + n / samplesPerBeat;
                    std::vector<MidiNote> segment;
                    for (std::size_t i = 0; i < clip.size(); ++i)
                    {
                        const auto& c = clip[i];
                        if (sounding[i] && c.end >= ppq - tiny && c.end < end - tiny)
                        {
                            segment.push_back ({ offset + static_cast<int> (std::llround ((c.end - ppq) * samplesPerBeat)), c.key, false });
                            sounding[i] = false;
                        }
                        if (c.start >= ppq - tiny && c.start < end - tiny)
                        {
                            segment.push_back ({ offset + static_cast<int> (std::llround ((c.start - ppq) * samplesPerBeat)), c.key, true });
                            sounding[i] = true;
                        }
                    }
                    std::stable_sort (segment.begin(), segment.end(), [] (const MidiNote& a, const MidiNote& b) { return a.offset < b.offset || (a.offset == b.offset && ! a.on && b.on); });
                    events.insert (events.end(), segment.begin(), segment.end());
                    offset += n;
                    const bool reachesLoopEnd = ppq < loopEnd - tiny && end > loopEnd - 0.5 / samplesPerBeat;
                    ppq = reachesLoopEnd ? loopStart : end;
                    wrapped = reachesLoopEnd;
                }
                HostTransport t;
                t.playing = true;
                t.ppq = blockPpq;
                t.bpm = bpm;
                t.barStartPpq = std::floor (blockPpq / 4.0) * 4.0;
                t.loopStart = loopStart;
                t.loopEnd = loopEnd;
                std::fill (left.begin(), left.end(), 0.0f);
                std::fill (right.begin(), right.end(), 0.0f);
                float* out[] = { left.data(), right.data() };
                player.process (&s, t, events.data(), static_cast<int> (events.size()), out, 2, frames);
                for (int i = 0; i < frames; ++i)
                {
                    const int heardAt = at + i - latency;
                    if (heardAt >= 0 && heardAt < total)
                        heard[static_cast<std::size_t> (heardAt)] = left[static_cast<std::size_t> (i)];
                }
                at += frames;
            }
            return heard;
        }
    };

    /** The largest difference between [a] and [b] over [length] samples from [fromA] and [fromB]. */
    float largestDifference (const std::vector<float>& a, int fromA, const std::vector<float>& b, int fromB, int length)
    {
        float most = 0.0f;
        for (int i = 0; i < length; ++i)
            most = std::max (most, std::abs (a[static_cast<std::size_t> (fromA + i)] - b[static_cast<std::size_t> (fromB + i)]));
        return most;
    }

    float loudest (const std::vector<float>& x, int from, int length)
    {
        float most = 0.0f;
        for (int i = from; i < from + length; ++i)
            most = std::max (most, std::abs (x[static_cast<std::size_t> (i)]));
        return most;
    }

    /** The sample of [take] at timeline sample [t], for a line on the bar at [barPpq] (the host started at [fromPpq]). */
    float expected (const LineScore& s, const LineTake& take, double fromPpq, double barPpq, int t)
    {
        const auto frame = static_cast<std::int64_t> (t) - std::llround ((barPpq - fromPpq) * samplesPerBeat);
        const auto index = frame - take.origin;
        if (index < 0 || index >= take.length())
            return 0.0f;
        return take.channels[0][static_cast<std::size_t> (index)] * s.gain;
    }

    int firstSoundAt (const std::vector<float>& x)
    {
        for (std::size_t i = 0; i < x.size(); ++i)
            if (std::abs (x[i]) > 1e-6f)
                return static_cast<int> (i);
        return -1;
    }

    int toSample (double ppqFromStart) { return static_cast<int> (std::llround (ppqFromStart * samplesPerBeat)); }
}

TEST_CASE ("lyrics split into lines and blocks at blank lines", "[play]")
{
    const auto lines = splitIntoLines ("one\ntwo\n\n  \nthree\r\nfour\n");
    CHECK (lines.texts == std::vector<std::string> { "one", "two", "three", "four" });
    CHECK (lines.blocks == std::vector<int> { 0, 0, 1, 1 });
}

TEST_CASE ("a line with a pickup gets a take with it and one on the bar line", "[play]")
{
    const auto s = score ("I am the voice of the machine\nEvery word right on the beat");
    REQUIRE (s->lines.size() == 2);
    const auto& first = s->lines[0];
    CHECK (first.withPickup->pickupSlots == 2);
    CHECK (first.onBar->pickupSlots == 0);
    CHECK (first.withPickup->firstSound < -samplesPerBeat / 2);
    CHECK (first.onBar->firstSound > -0.15 * rate);
    CHECK (first.onBar->syllables.front().slot == 0);
    CHECK (first.onBar->bars == first.withPickup->bars);
    /* "Every" starts on the one: no second take */
    CHECK (s->lines[1].withPickup == s->lines[1].onBar);
    CHECK (first.next == 1);
    CHECK (s->lines[1].next == -1);
}

TEST_CASE ("a note a beat before the bar line plays the line with its pickup, sample for sample", "[play]")
{
    const auto s = score ("I am the voice of the machine");
    const auto& take = *s->lines[0].withPickup;
    Host host;
    const auto heard = host.run (*s, 0.0, 12.0, { { 3.0, 36, true }, { 7.0, 36, false } });
    const int bar = toSample (4.0);
    CHECK (std::abs (firstSoundAt (heard) - (bar + static_cast<int> (take.firstSound))) <= 48);
    int differences = 0;
    for (int t = 0; t < static_cast<int> (heard.size()); ++t)
        if (std::abs (heard[static_cast<std::size_t> (t)] - expected (*s, take, 0.0, 4.0, t)) > 1e-6f)
            ++differences;
    CHECK (differences == 0);
}

TEST_CASE ("a note on the bar line plays the line without its pickup", "[play]")
{
    const auto s = score ("I am the voice of the machine");
    const auto& take = *s->lines[0].onBar;
    Host host;
    const auto heard = host.run (*s, 0.0, 12.0, { { 4.0, 36, true }, { 8.0, 36, false } });
    /* the take comes in a little after its start, faded in over the silence before its first sound */
    INFO ("first sound " << take.firstSound << " origin " << take.origin << " end " << take.end() << " voice end " << take.voiceEnd);
    for (int t = 0; t < static_cast<int> (heard.size()); t += 7)
    {
        INFO ("t " << t << " frame " << t - 96000);
        REQUIRE (std::abs (heard[static_cast<std::size_t> (t)] - expected (*s, take, 0.0, 4.0, t)) < 1e-4f);
    }
    /* the consonants before the first vowel still sound before the bar line, thanks to the latency */
    CHECK (firstSoundAt (heard) < toSample (4.0));
}

TEST_CASE ("a note that stops early finishes the syllable it is in", "[play]")
{
    const auto s = score ("Every word right on the beat");
    const auto& take = *s->lines[0].withPickup;
    const auto& word = take.syllables[2]; // "word", on slot 4
    const double off = 4.0 + (static_cast<double> (word.vowelStart) + 0.3 * static_cast<double> (word.end - word.vowelStart)) / samplesPerBeat;
    Host host;
    const auto heard = host.run (*s, 0.0, 12.0, { { 3.0, 36, true }, { off, 36, false } });
    const int bar = toSample (4.0);
    const int end = bar + static_cast<int> (word.end);
    CHECK (std::abs (heard[static_cast<std::size_t> (end - 10)] - expected (*s, take, 0.0, 4.0, end - 10)) < 1e-6f);
    float after = 0.0f;
    for (int t = end + 400; t < static_cast<int> (heard.size()); ++t)
        after = std::max (after, std::abs (heard[static_cast<std::size_t> (t)]));
    CHECK (after == 0.0f);
}

TEST_CASE ("a note that ends before its line starts plays nothing", "[play]")
{
    const auto s = score ("Every word right on the beat");
    Host host;
    const auto heard = host.run (*s, 0.0, 12.0, { { 2.0, 36, true }, { 3.0, 36, false } });
    CHECK (firstSoundAt (heard) == -1);
}

TEST_CASE ("the next line takes over: the line before stops 10 ms before it sounds", "[play]")
{
    const auto s = score ("Turn the dial, push the key, robot vocal talk to me\nEvery word right on the beat");
    REQUIRE (s->lines[0].withPickup->bars == 2);
    const auto& second = *s->lines[1].withPickup;
    Host host;
    /* line 2 asked for on bar 2, while line 1 still has a bar to go */
    const auto heard = host.run (*s, 0.0, 16.0, { { 0.0, 36, true }, { 8.0, 36, false }, { 3.0, 37, true }, { 7.0, 37, false } });
    const int secondFirst = toSample (4.0) + static_cast<int> (second.firstSound);
    for (int t = secondFirst; t < secondFirst + 2'000; ++t)
        REQUIRE (std::abs (heard[static_cast<std::size_t> (t)] - expected (*s, second, 0.0, 4.0, t)) < 1e-6f);
}

TEST_CASE ("a held note goes on with the next line of its block, and stops at a blank line", "[play]")
{
    const auto s = score ("I am the voice of the machine\nEvery word right on the beat\n\nTurn the dial, push the key");
    const auto& first = *s->lines[0].withPickup;
    const auto& second = first.nextKeepsPickup ? *s->lines[1].withPickup : *s->lines[1].onBar;
    Host host;
    const auto heard = host.run (*s, 0.0, 24.0, { { 3.0, 36, true }, { 22.0, 36, false } });
    const double secondBar = 4.0 + first.bars * 4.0;
    const int t = toSample (secondBar) + static_cast<int> (second.syllables.front().vowelStart) + 100;
    CHECK (std::abs (heard[static_cast<std::size_t> (t)]) > 0.0f);
    CHECK (std::abs (heard[static_cast<std::size_t> (t)] - expected (*s, second, 0.0, secondBar, t)) < 1e-6f);
    /* the third line is in the next block: nothing after the second line's tail */
    const double thirdBar = secondBar + second.bars * 4.0;
    const int afterTail = toSample (thirdBar) + static_cast<int> (rate);
    float after = 0.0f;
    for (int i = afterTail; i < static_cast<int> (heard.size()); ++i)
        after = std::max (after, std::abs (heard[static_cast<std::size_t> (i)]));
    CHECK (after == 0.0f);
}

TEST_CASE ("a line keeps its own note when the note of the line before is held into it", "[play]")
{
    const auto s = score ("Every word right on the beat\nTurn the dial, push the key");
    const auto& second = *s->lines[1].withPickup;
    REQUIRE (s->lines[0].withPickup->bars == 1);
    Host host;
    /* as in the MIDI clip: each note from a beat before its bar line to the next line's bar line */
    const auto heard = host.run (*s, 0.0, 16.0, { { 3.0, 36, true }, { 8.0, 36, false }, { 7.0, 37, true }, { 12.0, 37, false } });
    const auto& last = second.syllables.back();
    for (int t = toSample (8.0) + static_cast<int> (second.syllables.front().vowelStart); t < toSample (8.0) + static_cast<int> (last.vowelStart); t += 11)
        REQUIRE (std::abs (heard[static_cast<std::size_t> (t)] - expected (*s, second, 0.0, 8.0, t)) < 1e-6f);
}

TEST_CASE ("a key let go and struck again on the bar line goes on with its line, as on a clip's loop point", "[play]")
{
    const auto s = score ("I am the voice of the machine");
    const auto& take = *s->lines[0].withPickup;
    Host host;
    /* the pickup note in the last beat of a looped clip, then the line's own note from the loop's start */
    const auto heard = host.run (*s, 0.0, 12.0, { { 3.0, 36, true }, { 4.0, 36, false }, { 4.0, 36, true }, { 8.0, 36, false } });
    int differences = 0;
    for (int t = 0; t < static_cast<int> (heard.size()); ++t)
        if (std::abs (heard[static_cast<std::size_t> (t)] - expected (*s, take, 0.0, 4.0, t)) > 1e-6f)
            ++differences;
    CHECK (differences == 0);
}

TEST_CASE ("play started inside a note goes on from the right syllable once the note is known", "[play]")
{
    const auto s = score ("Turn the dial, push the key, robot vocal talk to me");
    const auto& take = *s->lines[0].withPickup;
    Host host;
    /* the song plays once from the start: the plugin learns where the note starts */
    host.run (*s, 0.0, 16.0, { { 3.0, 36, true }, { 12.0, 36, false } });
    /* then play starts at bar 3, in the middle of the note: the host chases it with a note on at bar 3 */
    const auto heard = host.run (*s, 8.0, 4.0, { { 8.0, 36, true }, { 12.0, 36, false } });
    const int t = toSample (1.0);
    CHECK (std::abs (heard[static_cast<std::size_t> (t)] - expected (*s, take, 8.0, 4.0, t)) < 1e-6f);
}

TEST_CASE ("with the host stopped a note plays its line at once", "[play]")
{
    const auto s = score ("Every word right on the beat");
    Host host;
    host.playing = false;
    const auto heard = host.run (*s, 0.0, 4.0, { { 0.0, 36, true }, { 3.5, 36, false } });
    const int start = firstSoundAt (heard);
    CHECK (start >= 0);
    CHECK (start < 600);
}

TEST_CASE ("keys outside the lyrics play nothing", "[play]")
{
    const auto s = score ("Every word right on the beat");
    Host host;
    const auto heard = host.run (*s, 0.0, 8.0, { { 3.0, 35, true }, { 3.0, 37, true }, { 3.0, 60, true } });
    CHECK (firstSoundAt (heard) == -1);
}


TEST_CASE ("a line that plays goes over to a newer score where it is, with a short crossfade", "[play]")
{
    const auto a = score ("I am the voice of the machine");
    const auto b = score ("Turn the dial, push the key", "boombap");
    b->generation = 2;
    const auto& was = *a->lines[0].withPickup;
    const auto& now = *b->lines[0].withPickup;
    Host host;
    host.newer = b.get();
    host.newerFrom = 5.5;
    const auto heard = host.run (*a, 0.0, 10.0, { { 3.0, 36, true }, { 7.9, 36, false } });

    const int switched = static_cast<int> (std::ceil (5.5 * samplesPerBeat / host.block)) * host.block - latency;
    constexpr int fade = 384;
    REQUIRE (loudest (heard, switched - 2'000, 2'000) > 0.01f);
    int differences = 0;
    for (int t = 0; t < static_cast<int> (heard.size()); ++t)
    {
        const auto d = t - switched;
        float want = 0.0f;
        if (d < 0)
            want = expected (*a, was, 0.0, 4.0, t);
        else if (d < fade)
            want = expected (*a, was, 0.0, 4.0, t) * static_cast<float> (fade - d) / fade + expected (*b, now, 0.0, 4.0, t) * static_cast<float> (d) / fade;
        else if (t < toSample (7.5))
            want = expected (*b, now, 0.0, 4.0, t);
        else
            continue;
        if (std::abs (heard[static_cast<std::size_t> (t)] - want) > 1e-5f)
            ++differences;
    }
    CHECK (differences == 0);
    CHECK (host.player.oldestGenerationInUse() == 2);
}

TEST_CASE ("a line whose key is down waits for its bar line, and says so until it sounds", "[play]")
{
    const auto s = score ("Every word right on the beat");
    LinePlayer player;
    player.prepare (rate, latency);
    std::vector<float> left (512), right (512);
    float* out[] = { left.data(), right.data() };
    std::map<double, LinePlayer::Now> seen;
    /* the key goes down halfway through bar 1; the line starts on bar 2 (beat 4) */
    for (int at = 0; at < toSample (6.0); at += 512)
    {
        const double ppq = at / samplesPerBeat;
        std::vector<MidiNote> notes;
        const int noteAt = toSample (2.0) - at;
        if (noteAt >= 0 && noteAt < 512)
            notes.push_back ({ noteAt, 36, true });
        HostTransport t;
        t.playing = true;
        t.ppq = ppq;
        t.bpm = bpm;
        t.barStartPpq = std::floor (ppq / 4.0) * 4.0;
        player.process (s.get(), t, notes.data(), static_cast<int> (notes.size()), out, 2, 512);
        /* what is heard at the end of the block, a latency behind the notes */
        seen[(at + 512 - latency) / samplesPerBeat] = player.now();
    }
    const auto at = [&seen] (double beat) { return seen.lower_bound (beat)->second; };
    CHECK (at (1.5).waiting == -1);
    CHECK (at (2.5).waiting == 0);
    CHECK (at (2.5).line == -1);
    CHECK (at (3.5).waiting == 0);
    CHECK (at (4.5).waiting == -1);
    CHECK (at (4.5).line == 0);
}

TEST_CASE ("a line the newer score no longer has plays on as it was", "[play]")
{
    const auto a = score ("I am the voice of the machine\nEvery word right on the beat");
    const auto b = score ("I am the voice of the machine");
    b->generation = 2;
    const auto& take = *a->lines[1].withPickup;
    Host host;
    host.newer = b.get();
    host.newerFrom = 5.5;
    const auto heard = host.run (*a, 0.0, 10.0, { { 3.0, 37, true }, { 7.9, 37, false } });
    int differences = 0;
    for (int t = 0; t < toSample (7.5); ++t)
        if (std::abs (heard[static_cast<std::size_t> (t)] - expected (*a, take, 0.0, 4.0, t)) > 1e-6f)
            ++differences;
    CHECK (differences == 0);
}

TEST_CASE ("the line on the loop's first bar plays every time round, whatever the host does at the loop point", "[play][loop]")
{
    const auto s = score ("I am the voice of the machine\nEvery word right on the beat");
    REQUIRE (s->lines[0].withPickup->bars == 1);
    REQUIRE (s->lines[1].withPickup->bars == 1);
    LoopingHost host;
    SECTION ("a host that does not chase notes, as Bitwig") { host.chases = false; }
    SECTION ("a host that chases notes, as Live") { host.chases = true; }
    SECTION ("a block that runs over the loop's end") { host.splitsAtLoop = false; }
    SECTION ("a block that runs over the loop's end, the notes chased") { host.splitsAtLoop = false; host.chases = true; }
    /* the clip as it is dragged: each note from a beat before its bar line, the loop over the two bars of the lines */
    const auto heard = host.run (*s, 0.0, 4.0 + 3 * 8.0, { { 36, 3.0, 8.0 }, { 37, 7.0, 12.0 } });
    const int loop = toSample (8.0);
    const auto round = [] (int k) { return toSample (4.0 + 8.0 * k); };
    for (int k = 0; k < 3; ++k)
    {
        INFO ("time round " << k);
        CHECK (loudest (heard, round (k), toSample (3.0)) > 0.01f);
    }
    /* every time round as the first time, but for what the first time had no time before it for */
    CHECK (largestDifference (heard, round (1), heard, round (0), loop - latency) < 1e-6f);
    CHECK (largestDifference (heard, round (2), heard, round (1), loop) < 1e-6f);
}

TEST_CASE ("a note on the loop's first sample plays its line every time round, whatever the host does at the loop point", "[play][loop]")
{
    const auto s = score ("I am the voice of the machine\nEvery word right on the beat");
    LoopingHost host;
    SECTION ("a host that does not chase notes, as Bitwig") { host.chases = false; }
    SECTION ("a host that chases notes, as Live") { host.chases = true; }
    SECTION ("a block that runs over the loop's end") { host.splitsAtLoop = false; }
    /* the clip as PICKUP off drags it: each note from its bar line to the next, so the host strikes the first right after it jumps back */
    const auto heard = host.run (*s, 0.0, 4.0 + 3 * 8.0, { { 36, 4.0, 8.0 }, { 37, 8.0, 12.0 } });
    const int loop = toSample (8.0);
    const auto round = [] (int k) { return toSample (4.0 + 8.0 * k); };
    for (int k = 0; k < 3; ++k)
    {
        INFO ("time round " << k);
        CHECK (loudest (heard, round (k), toSample (3.0)) > 0.01f);
    }
    CHECK (largestDifference (heard, round (2), heard, round (1), loop) < 1e-6f);
}

TEST_CASE ("a note a few samples after the bar line plays on that bar line", "[play][loop]")
{
    const auto s = score ("I am the voice of the machine");
    const auto& take = *s->lines[0].onBar;
    Host host;
    const auto heard = host.run (*s, 0.0, 12.0, { { 4.0 + 5.0 / samplesPerBeat, 36, true }, { 8.0, 36, false } });
    float most = 0.0f;
    for (int t = toSample (4.0); t < toSample (8.0); ++t)
        most = std::max (most, std::abs (heard[static_cast<std::size_t> (t)] - expected (*s, take, 0.0, 4.0, t)));
    CHECK (most < 1e-4f);
}

TEST_CASE ("with the loop on, a song that plays after the loop's end plays its lines", "[play][loop]")
{
    const auto s = score ("I am the voice of the machine");
    const auto& take = *s->lines[0].withPickup;
    Host host;
    host.loop = std::pair { 0.0, 4.0 };
    const auto heard = host.run (*s, 8.0, 12.0, { { 11.0, 36, true }, { 16.0, 36, false } });
    int differences = 0;
    for (int t = 0; t < static_cast<int> (heard.size()); ++t)
        if (std::abs (heard[static_cast<std::size_t> (t)] - expected (*s, take, 8.0, 12.0, t)) > 1e-6f)
            ++differences;
    CHECK (differences == 0);
}

TEST_CASE ("play started inside a note the host does not chase plays on from where the note was seen", "[play][loop]")
{
    const auto s = score ("Turn the dial, push the key, robot vocal talk to me");
    REQUIRE (s->lines[0].withPickup->bars == 2);
    Host host;
    /* the song plays once from the start: a note that stops in the middle of the line's second bar */
    const auto once = host.run (*s, 0.0, 16.0, { { 3.0, 36, true }, { 10.0, 36, false } });
    /* play from bar 3: no note on there, but the plugin remembers the note, and where it stopped */
    const auto heard = host.run (*s, 8.0, 8.0, {});
    CHECK (loudest (heard, 0, toSample (2.0)) > 0.01f);
    CHECK (largestDifference (heard, 0, once, toSample (8.0), toSample (8.0)) < 1e-6f);
}

TEST_CASE ("a remembered note the song no longer has is forgotten once play goes past it", "[play][loop]")
{
    const auto s = score ("Turn the dial, push the key, robot vocal talk to me");
    Host host;
    host.run (*s, 0.0, 16.0, { { 3.0, 36, true }, { 12.0, 36, false } });
    /* the note is deleted from the clip and the song plays past where it started */
    host.run (*s, 0.0, 8.0, {});
    const auto heard = host.run (*s, 8.0, 4.0, {});
    CHECK (firstSoundAt (heard) == -1);
}

TEST_CASE ("a host that chases notes when play starts, but not when the loop goes round, still plays the loop's first line", "[play][loop]")
{
    const auto s = score ("I am the voice of the machine\nEvery word right on the beat");
    LoopingHost host;
    const std::vector<Span> clip { { 36, 3.0, 8.0 }, { 37, 7.0, 12.0 } };
    host.run (*s, 0.0, 4.0 + 8.0, clip);
    /* play from inside the first note: the host chases it, as Bitwig does with Note Chase on, but not at the loop point */
    host.chasesOnStart = true;
    const auto heard = host.run (*s, 5.0, 7.0 + 8.0, clip);
    CHECK (loudest (heard, toSample (7.0), toSample (3.0)) > 0.01f);
}

TEST_CASE ("once the host is seen chasing notes itself, a note it leaves out stays out, as in a muted clip", "[play][loop]")
{
    const auto s = score ("Turn the dial, push the key, robot vocal talk to me");
    Host host;
    host.run (*s, 0.0, 16.0, { { 3.0, 36, true }, { 10.0, 36, false } });
    /* play from bar 3: the host chases the note */
    host.run (*s, 8.0, 2.0, { { 8.0, 36, true }, { 10.0, 36, false } });
    /* the clip is muted: play from bar 3 again, and the host sends nothing */
    const auto heard = host.run (*s, 8.0, 4.0, {});
    CHECK (firstSoundAt (heard) == -1);
}

TEST_CASE ("how long a verse takes to render", "[.bench]")
{
    static const auto lyricsParser = std::make_shared<const Lyrics> (testData::lexicon());
    LineRenderer renderer (lyricsParser, VoiceRegistry::standard());
    ScoreRequest request;
    std::string lyrics;
    for (int i = 0; i < 4; ++i)
        lyrics += "I am the voice of the machine\nEvery word right on the beat\nTurn the dial, push the key\nRobot vocal, talk to me\n\n";
    request.lyrics = lyrics;
    request.bpm = 120.0;
    request.sampleRate = 48'000.0;
    for (const auto& [effect, space] : std::vector<std::pair<std::string, std::string>> { { "dry", "none" }, { "monotone", "none" }, { "mouthtube", "bigplate" }, { "spellchip", "delay316" } })
    {
        request.song.effect = effect;
        request.song.space = space;
        const auto started = std::chrono::steady_clock::now();
        const auto s = renderer.render (request);
        const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - started).count();
        std::size_t samples = 0;
        for (const auto& line : s->lines)
            samples += static_cast<std::size_t> (line.withPickup->length()) + (line.onBar != line.withPickup ? static_cast<std::size_t> (line.onBar->length()) : 0);
        printf ("%s + %s: 16 lines in %.0f ms, %.1f MB of audio\n", effect.c_str(), space.c_str(), ms, samples * 4.0 / 1e6);
    }
}

TEST_CASE ("a stutter in a song from 0.2 on ends where the next syllable starts, which then sounds as it would without", "[play][stutter]")
{
    static const auto lyricsParser = std::make_shared<const Lyrics> (testData::lexicon());
    LineRenderer renderer (lyricsParser, VoiceRegistry::standard());
    /* in ROBOT 8THS the syllables are two steps apart: eight repeats in 32nds would take four */
    const auto take = [&] (int repeats, bool fits) {
        ScoreRequest request;
        request.song.flow = "robot8";
        request.lyrics = "Hear the voice of the machine";
        request.bpm = bpm;
        request.sampleRate = rate;
        request.stuttersFit = fits;
        SongLine line { request.lyrics };
        if (repeats > 0)
            line.stutters[0] = repeats;
        request.song.lines = { line };
        return renderer.render (request)->lines[0].withPickup;
    };
    const auto plain = take (0, true);
    REQUIRE (plain->syllables.size() >= 2);
    const auto nextStarts = plain->syllables[1].start;
    /* the samples from where the second syllable starts, and how far they differ from the line without a stutter */
    const auto difference = [&] (const LineTake& t) {
        double most = 0.0;
        for (auto frame = nextStarts; frame < t.end() && frame < plain->end(); ++frame)
            most = std::max (most, static_cast<double> (std::abs (t.channels[0][static_cast<std::size_t> (frame - t.origin)] - plain->channels[0][static_cast<std::size_t> (frame - plain->origin)])));
        return most;
    };
    for (const int repeats : { 2, 4, 8 })
    {
        INFO (repeats);
        const auto fitted = take (repeats, true);
        REQUIRE (fitted->origin == plain->origin);
        CHECK (difference (*fitted) < 1e-6);
        /* the stutter is there: the first syllable sounds otherwise */
        double changed = 0.0;
        for (auto frame = plain->syllables[0].start; frame < nextStarts; ++frame)
            changed = std::max (changed, static_cast<double> (std::abs (fitted->channels[0][static_cast<std::size_t> (frame - fitted->origin)] - plain->channels[0][static_cast<std::size_t> (frame - plain->origin)])));
        CHECK (changed > 0.01);
    }
    /* a song of 0.1 keeps its stutters as they sounded: eight repeats run over the next syllable */
    CHECK (difference (*take (8, false)) > 0.01);
}
