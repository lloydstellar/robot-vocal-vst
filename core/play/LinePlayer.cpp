#include "play/LinePlayer.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace rv
{
    namespace
    {
        constexpr double sameTime = 1e-4; // quarter notes: well under a sample at any tempo
        constexpr std::int64_t noFade = std::numeric_limits<std::int64_t>::min();
        constexpr double quartersPerLineBar = 4.0; // the flows put four beats in a bar
        constexpr double longestRememberedNote = 64.0;

        std::int64_t toFrames (double x) { return static_cast<std::int64_t> (std::llround (x)); }
    }

    void NoteMemory::add (const Entry& e)
    {
        ++version;
        if (count < capacity)
            entries[static_cast<std::size_t> (count++)] = e;
        else
        {
            entries[static_cast<std::size_t> (nextSlot)] = e;
            nextSlot = (nextSlot + 1) % capacity;
        }
    }

    void NoteMemory::noteOn (int key, double ppq)
    {
        for (int i = 0; i < count; ++i)
        {
            auto& e = entries[static_cast<std::size_t> (i)];
            if (e.key == key && std::abs (e.start - ppq) < sameTime)
            {
                if (e.end >= 0.0)
                    ++version;
                e.end = -1.0;
                return;
            }
        }
        add ({ key, ppq, -1.0 });
    }

    void NoteMemory::noteOff (int key, double ppq)
    {
        Entry* latest = nullptr;
        for (int i = 0; i < count; ++i)
        {
            auto& e = entries[static_cast<std::size_t> (i)];
            if (e.key == key && e.start <= ppq + sameTime && (latest == nullptr || e.start > latest->start))
                latest = &e;
        }
        if (latest != nullptr && std::abs (latest->end - ppq) >= sameTime)
        {
            latest->end = ppq;
            ++version;
        }
    }

    std::optional<double> NoteMemory::startBefore (int key, double ppq) const
    {
        std::optional<double> best;
        for (int i = 0; i < count; ++i)
        {
            const auto& e = entries[static_cast<std::size_t> (i)];
            if (e.key != key || e.start >= ppq - sameTime)
                continue;
            const bool sounding = e.end < 0.0 ? ppq - e.start < longestRememberedNote : e.end > ppq + sameTime;
            if (sounding && (! best || e.start > *best))
                best = e.start;
        }
        return best;
    }

    void LinePlayer::prepare (double sampleRate, int latencySamples)
    {
        rate = sampleRate;
        latency = latencySamples;
        fade = std::max (1, static_cast<int> (std::lround (sampleRate * 0.008)));
        reset();
    }

    void LinePlayer::reset()
    {
        for (auto& v : voices)
            v = Voice {};
        held.fill (false);
        firstBlock = true;
        wasPlaying = false;
        nowLine = -1;
        nowSyllable = -1;
    }

    double LinePlayer::barAtOrAfter (double ppq) const
    {
        const double start = host.barStartPpq.value_or (0.0);
        const double length = host.barQuarters > 0.0 ? host.barQuarters : 4.0;
        return start + std::ceil ((ppq - start - sameTime) / length) * length;
    }

    std::int64_t LinePlayer::frameOf (const Voice& v, double timelineSamples) const
    {
        return toFrames (timelineSamples - timeline (v.barPpq));
    }

    void LinePlayer::cutAt (Voice& v, std::int64_t frame) { v.cut = std::min (v.cut, frame); }

    bool LinePlayer::leadsOn (const Voice& v) const
    {
        if (v.note < 0 || ! held[static_cast<std::size_t> (v.note)] || v.successorScheduled || v.score == nullptr || v.cut != endOfTime)
            return false;
        const auto* line = v.score->line (v.line);
        return line != nullptr && line->next >= 0;
    }

    void LinePlayer::detachAll (double outputTimeline)
    {
        for (auto& v : voices)
        {
            if (! v.active || v.detached)
                continue;
            const auto index = frameOf (v, outputTimeline) - v.take->origin;
            if (! v.started || index < 0 || index >= v.take->length())
            {
                v.active = false;
                continue;
            }
            const auto f = index + v.take->origin;
            v.detached = true;
            v.cursor = index;
            /* a voice already fading after its cut keeps only what is left of that fade */
            v.fadeLeft = f >= v.cut ? static_cast<int> (std::max<std::int64_t> (0, fade - (f - v.cut))) : fade;
            v.note = -1;
        }
        held.fill (false);
    }

    void LinePlayer::startLine (const LineScore& score, int line, const LineTake& take, double barPpq, int note, bool ownNote, double nowTimeline)
    {
        /*
         * The same line on the same bar: a second note for it. Its own note takes
         * it over from a held one that went on into it; a held note never takes
         * it from its own, or letting go of the held note would stop it. A key
         * let go and struck again before the line stopped (a looped clip does
         * this on its loop point) lets the line go on.
         */
        for (auto& v : voices)
            if (v.active && ! v.detached && v.score == &score && v.line == line && std::abs (v.barPpq - barPpq) < sameTime)
            {
                if (! ownNote)
                    return;
                v.note = note;
                if (v.releasedKey == note && frameOf (v, nowTimeline - latency) < v.cut)
                    v.cut = v.cutBeforeRelease;
                v.releasedKey = -1;
                return;
            }

        const double bar = timeline (barPpq);
        const double makeWay = rate * 0.010;
        std::int64_t ownCut = endOfTime;
        for (auto& v : voices)
        {
            if (! v.active || v.detached)
                continue;
            const double otherBar = timeline (v.barPpq);
            /*
             * A voice that still runs when the other line sounds stops 10 ms before
             * it. One that ends before, as a take that made way for the next line
             * does (give or take the few ms each take is shifted by), is left alone.
             */
            if (v.barPpq < barPpq - sameTime)
            {
                /* an earlier line */
                const auto stop = toFrames (bar + static_cast<double> (take.firstSound) - makeWay - otherBar);
                if (static_cast<double> (v.take->voiceEnd) > static_cast<double> (stop) + makeWay)
                    cutAt (v, stop);
            }
            else if (v.barPpq > barPpq + sameTime)
            {
                /* a later line was asked for first: this one makes way for it */
                const auto stop = toFrames (otherBar + static_cast<double> (v.take->firstSound) - makeWay - bar);
                if (static_cast<double> (take.voiceEnd) > static_cast<double> (stop) + makeWay)
                    ownCut = std::min (ownCut, stop);
            }
            else
            {
                /* another line on the same bar: the newest note wins */
                cutAt (v, frameOf (v, nowTimeline - latency));
            }
        }

        Voice* slot = nullptr;
        for (auto& v : voices)
            if (! v.active)
            {
                slot = &v;
                break;
            }
        if (slot == nullptr)
            slot = &*std::min_element (voices.begin(), voices.end(), [] (const Voice& a, const Voice& b) { return a.barPpq < b.barPpq; });

        *slot = Voice {};
        slot->active = true;
        slot->score = &score;
        slot->take = &take;
        slot->line = line;
        slot->barPpq = barPpq;
        slot->note = note;
        slot->cut = ownCut;
        slot->fadeInFrom = noFade;
    }

    void LinePlayer::releaseNote (int key, double ppq)
    {
        const double at = timeline (ppq);
        for (auto& v : voices)
        {
            if (! v.active || v.note != key)
                continue;
            v.note = -1;
            v.releasedKey = key;
            v.cutBeforeRelease = v.cut;
            const auto& take = *v.take;
            const auto off = frameOf (v, at);
            const auto outputNow = frameOf (v, at - latency);
            if (off >= take.voiceEnd || take.syllables.empty())
                continue;
            const auto& syllables = take.syllables;
            /* the syllable that is being said: the last one whose vowel has started */
            int running = -1;
            for (int i = 0; i < static_cast<int> (syllables.size()); ++i)
                if (syllables[static_cast<std::size_t> (i)].vowelStart <= off)
                    running = i;
            if (running < 0)
            {
                /* no vowel yet: the line does not start, or stops where it has got to */
                if (outputNow < take.origin)
                    v.active = false;
                else
                    cutAt (v, outputNow);
                continue;
            }
            /* in the last syllable nothing is left to stop: it ends and its echoes ring on */
            if (running + 1 == static_cast<int> (syllables.size()))
                continue;
            const auto& s = syllables[static_cast<std::size_t> (running)];
            if (off < s.end)
                cutAt (v, s.end);
            else
                cutAt (v, std::max (syllables[static_cast<std::size_t> (running + 1)].start, outputNow));
        }
    }

    void LinePlayer::scheduleSuccessors (double blockEndTimeline)
    {
        const double outputEnd = blockEndTimeline - latency;
        for (std::size_t i = 0; i < voices.size(); ++i)
        {
            auto& v = voices[i];
            if (! v.active || v.detached || ! leadsOn (v))
                continue;
            const auto* line = v.score->line (v.line);
            const auto* next = v.score->line (line->next);
            const auto* take = v.take->nextKeepsPickup ? next->withPickup.get() : next->onBar.get();
            const double nextBar = v.barPpq + v.take->bars * quartersPerLineBar;
            /* decided as late as possible: when its first sound falls in this block */
            if (timeline (nextBar) + static_cast<double> (take->firstSound) >= outputEnd)
                continue;
            v.successorScheduled = true;
            const auto& score = *v.score;
            const int note = v.note;
            startLine (score, line->next, *take, nextBar, note, false, blockEndTimeline);
        }
    }

    void LinePlayer::render (Voice& v, double blockStartTimeline, float* const* out, int channels, int frames)
    {
        const auto& take = *v.take;
        const auto length = take.length();
        if (length == 0)
        {
            v.active = false;
            return;
        }
        const float gain = v.score->gain;
        const bool stereo = take.channels.size() > 1;
        if (v.detached)
        {
            for (int i = 0; i < frames; ++i)
            {
                if (v.fadeLeft <= 0 || v.cursor >= length)
                {
                    v.active = false;
                    return;
                }
                const float g = gain * static_cast<float> (v.fadeLeft--) / static_cast<float> (fade);
                const auto k = static_cast<std::size_t> (v.cursor++);
                const float left = take.channels[0][k] * g;
                out[0][i] += left;
                if (channels > 1)
                    out[1][i] += stereo ? take.channels[1][k] * g : left;
            }
            return;
        }
        const auto first = frameOf (v, blockStartTimeline - latency);
        for (int i = 0; i < frames; ++i)
        {
            const auto f = first + i;
            const auto index = f - take.origin;
            if (index < 0)
                continue;
            if (index >= length)
            {
                /* a line whose note is still down stays, silent, until the next line of its block takes over */
                if (! leadsOn (v))
                    v.active = false;
                return;
            }
            if (! v.started)
            {
                v.started = true;
                v.fadeInFrom = index > 0 ? f : noFade;
            }
            float g = gain;
            if (f >= v.cut)
            {
                const auto d = f - v.cut;
                if (d >= fade)
                {
                    v.active = false;
                    return;
                }
                g *= 1.0f - static_cast<float> (d) / static_cast<float> (fade);
            }
            if (v.fadeInFrom != noFade && f - v.fadeInFrom < fade)
                g *= static_cast<float> (f - v.fadeInFrom) / static_cast<float> (fade);
            const auto k = static_cast<std::size_t> (index);
            const float left = take.channels[0][k] * g;
            const float right = stereo ? take.channels[1][k] * g : left;
            out[0][i] += left;
            if (channels > 1)
                out[1][i] += right;
        }
    }

    void LinePlayer::process (const LineScore* score, const HostTransport& transport, const MidiNote* notes, int noteCount, float* const* out, int channels, int frames)
    {
        host = transport;
        const double bpm = transport.bpm > 1.0 ? transport.bpm : 120.0;
        samplesPerBeat = 60.0 * rate / bpm;

        double ppq0;
        if (transport.playing)
        {
            ppq0 = transport.ppq;
            if (! wasPlaying)
            {
                /* the clock changes from our own to the host's: what played on ours fades out */
                detachAll (freeClock - latency);
                firstBlock = true;
            }
            else if (std::abs (ppq0 - expectedPpq) > 1e-3)
            {
                /* a jump or the loop going round: what plays fades out, the host sends the notes again */
                detachAll (timeline (expectedPpq) - latency);
                firstBlock = true;
            }
        }
        else
        {
            if (wasPlaying)
                detachAll (timeline (expectedPpq) - latency);
            ppq0 = freeClock / samplesPerBeat;
        }
        const double blockStart = timeline (ppq0);

        for (int n = 0; n < noteCount; ++n)
        {
            const auto& note = notes[n];
            if (note.key < 0 || note.key > 127)
                continue;
            double ppq = ppq0 + note.offset / samplesPerBeat;
            bool atLoopStart = false;
            if (transport.playing && transport.loopStart && transport.loopEnd && *transport.loopEnd > *transport.loopStart && ppq >= *transport.loopEnd - sameTime)
            {
                ppq = *transport.loopStart + (ppq - *transport.loopEnd);
                atLoopStart = std::abs (ppq - *transport.loopStart) < sameTime;
            }
            const auto key = static_cast<std::size_t> (note.key);
            if (! note.on)
            {
                if (! held[key])
                    continue;
                held[key] = false;
                if (transport.playing)
                    memory.noteOff (note.key, ppq);
                releaseNote (note.key, ppq);
                continue;
            }
            if (held[key])
                releaseNote (note.key, ppq);
            held[key] = true;
            const auto* line = score != nullptr ? score->line (note.key - baseKey) : nullptr;
            if (line == nullptr)
                continue;
            const double nowTimeline = blockStart + note.offset;
            if (transport.playing)
            {
                /* a note the host chases when play starts inside it: go on where it was */
                double anchor = ppq;
                bool chased = false;
                if ((firstBlock && note.offset == 0) || atLoopStart)
                    if (const auto start = memory.startBefore (note.key, ppq))
                    {
                        anchor = *start;
                        chased = true;
                    }
                if (! chased)
                    memory.noteOn (note.key, ppq);
                const double bar = barAtOrAfter (anchor);
                const double room = (bar - anchor) * samplesPerBeat + latency;
                const auto* take = -static_cast<double> (line->withPickup->firstSound) <= room ? line->withPickup.get() : line->onBar.get();
                startLine (*score, note.key - baseKey, *take, bar, note.key, true, nowTimeline);
            }
            else
            {
                /* the host stands still (a key pressed in the piano roll): the line starts at once, with its pickup */
                const auto& take = *line->withPickup;
                const double barTimeline = nowTimeline - latency - static_cast<double> (take.firstSound);
                startLine (*score, note.key - baseKey, take, barTimeline / samplesPerBeat, note.key, true, nowTimeline);
            }
        }

        scheduleSuccessors (blockStart + frames);
        for (auto& v : voices)
            if (v.active)
                render (v, blockStart, out, channels, frames);

        std::uint64_t oldest = score != nullptr ? score->generation : std::numeric_limits<std::uint64_t>::max();
        for (const auto& v : voices)
            if (v.active && v.score != nullptr)
                oldest = std::min (oldest, v.score->generation);
        oldestInUse = oldest;

        publishNow (blockStart + frames - latency);
        if (transport.playing)
        {
            firstBlock = false;
            expectedPpq = ppq0 + frames / samplesPerBeat;
        }
        else
            freeClock += frames;
        wasPlaying = transport.playing;
    }

    void LinePlayer::publishNow (double outputTimeline)
    {
        const Voice* latest = nullptr;
        for (const auto& v : voices)
            if (v.active && ! v.detached && v.started && v.take != nullptr && frameOf (v, outputTimeline) < v.cut && (latest == nullptr || v.barPpq > latest->barPpq))
                latest = &v;
        if (latest == nullptr)
        {
            nowLine = -1;
            nowSyllable = -1;
            return;
        }
        const auto f = frameOf (*latest, outputTimeline);
        const auto& take = *latest->take;
        int syllable = -1;
        for (int i = 0; i < static_cast<int> (take.syllables.size()); ++i)
            if (take.syllables[static_cast<std::size_t> (i)].start <= f)
                syllable = i;
        if (f >= take.voiceEnd + fade)
            syllable = -1;
        const double framesPerSlot = samplesPerBeat * quartersPerLineBar / take.slotsPerBar;
        const auto* line = latest->score->line (latest->line);
        nowOnBar = line != nullptr && line->onBar.get() == latest->take && line->onBar != line->withPickup;
        nowLine = latest->line;
        nowSyllable = syllable;
        nowSlot = static_cast<int> (std::floor (static_cast<double> (f) / framesPerSlot));
    }

    LinePlayer::Now LinePlayer::now() const
    {
        Now n;
        n.line = nowLine.load();
        n.syllable = nowSyllable.load();
        n.slot = nowSlot.load();
        n.pickup = n.slot < 0;
        n.onBar = nowOnBar.load();
        return n;
    }
}
