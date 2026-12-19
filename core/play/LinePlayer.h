#pragma once

#include "play/LineScore.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <vector>

namespace rv
{
    /** Where the host is, as it reports it for the first sample of a block. */
    struct HostTransport
    {
        bool playing = false;
        /** Quarter notes, where the MIDI of this block falls (the host sends it a latency early). */
        double ppq = 0.0;
        double bpm = 120.0;
        /** The bar the block starts in, when the host says. */
        std::optional<double> barStartPpq;
        double barQuarters = 4.0;
        /** The loop the host plays, in quarter notes, when it loops. */
        std::optional<double> loopStart, loopEnd;
    };

    struct MidiNote
    {
        int offset = 0;
        int key = 0;
        bool on = true;
    };

    /**
     * Where line notes started, remembered while the song plays, so a note that
     * the host chases (play pressed in the middle of a note) plays on from the
     * right syllable instead of starting its line again. Fixed size: it is
     * written on the audio thread.
     */
    class NoteMemory
    {
    public:
        struct Entry
        {
            int key = -1;
            double start = 0.0;
            double end = -1.0; // -1: not seen ending yet
            /** The block the note was last seen starting in, so one that no longer comes can be forgotten. */
            std::uint32_t seen = 0;
        };

        static constexpr int capacity = 512;

        void noteOn (int key, double ppq, std::uint32_t block = 0);
        void noteOff (int key, double ppq);

        /** The start of a remembered note on [key] that was sounding at [ppq] and started before it. */
        std::optional<double> startBefore (int key, double ppq) const;

        /** The remembered note on [key] that was sounding at [ppq] and started before it: the one that started last. */
        const Entry* soundingAt (int key, double ppq) const;

        /** Forgets the notes that start in [from, to) and were not seen starting in [block]: the host played past them. */
        void forgetUnseen (double from, double to, std::uint32_t block);

        void clear()
        {
            count = 0;
            nextSlot = 0;
            ++version;
        }

        int size() const { return count; }

        /** Changes with every change, so a copy elsewhere knows when it is out of date. */
        std::uint32_t changes() const { return version; }
        const Entry& at (int i) const { return entries[static_cast<std::size_t> (i)]; }
        void add (const Entry& e);

    private:
        std::array<Entry, capacity> entries {};
        int count = 0;
        int nextSlot = 0;
        std::uint32_t version = 0;
    };

    /**
     * Plays the lines of a LineScore when MIDI notes ask for them, on the
     * timeline of the host: "lines as notes". A note on key [baseKey] + n plays
     * line n. The line starts on the first bar line from the start of its note;
     * the time before that bar line is room for its pickup, and a line that has
     * no room plays its take without a pickup. The plugin reports [latency] to
     * the host, so the consonants before a beat can sound before it.
     *
     * A line sounds until its note stops (it finishes the syllable it is in), or
     * until the next line starts; a note held past the end of its line goes on
     * with the next line of the block. A line that plays when a newer score
     * comes (an edit, a new tempo) goes over to it where it is. Nothing here
     * allocates or locks: it runs on the audio thread.
     */
    class LinePlayer
    {
    public:
        static constexpr int maxVoices = 8;

        LinePlayer() { reset(); }

        void prepare (double sampleRate, int latencySamples);

        /** Silence at once and forget the held notes. */
        void reset();

        int baseKey = 36;

        /**
         * Renders [frames] samples into [out] (added to what is there), for the
         * notes of this block. [score] may be null: then nothing new starts.
         */
        void process (const LineScore* score, const HostTransport& transport, const MidiNote* notes, int noteCount, float* const* out, int channels, int frames);

        /**
         * How long after a bar line a note may start and still play its line on
         * that bar line, in quarter notes: hosts are a few samples out at times,
         * on a loop point above all.
         */
        double lateOnBar = 1.0 / 32.0;

        /** The lowest generation of score a voice still plays: older scores can be freed. */
        std::uint64_t oldestGenerationInUse() const { return oldestInUse.load(); }

        /** What plays now, for the panel: the line, the syllable and the slot in the line (negative in a pickup). */
        struct Now
        {
            int line = -1;
            int syllable = -1;
            int slot = 0;
            bool pickup = false;
            /** The line plays its take without the pickup: its note started on the bar line. */
            bool onBar = false;
            /** A line whose key is down and that waits for its bar line to come; -1: none. */
            int waiting = -1;
        };

        Now now() const;

        NoteMemory memory;

    private:
        struct Voice
        {
            bool active = false;
            const LineScore* score = nullptr;
            const LineTake* take = nullptr;
            int line = -1;
            /** The bar line the line starts on, in quarter notes on the host's timeline. */
            double barPpq = 0.0;
            /** The note that started this line or the lines before it in its chain; -1 when released. */
            int note = -1;
            bool successorScheduled = false;
            /** Frames from the bar line: where it stops (with a short fade), and where it came in. */
            std::int64_t cut = 0;
            /** The key let go last, and where the line was to stop before that: struck again in time, the line goes on. */
            int releasedKey = -1;
            std::int64_t cutBeforeRelease = 0;
            std::int64_t fadeInFrom = 0;
            bool started = false;
            /** Cut loose from the timeline (the host jumped or stopped): it fades out from [cursor] on its own. */
            bool detached = false;
            std::int64_t cursor = 0;
            int fadeLeft = 0;
        };

        /**
         * One stretch of the host's timeline: a block, or the part of one before
         * or after the loop point. The notes are those of the whole block; the
         * part plays those whose offsets, less [offsetBase], fall in it.
         */
        void processPart (const LineScore* score, const HostTransport& transport, const MidiNote* notes, int noteCount, int offsetBase,
            float* const* out, int channels, int frames);
        /** Starts the line of a note on [key] that started at [anchor] (on the host's timeline), for a note that arrives at [nowTimeline]. */
        void playNote (const LineScore& score, int key, double anchor, double nowTimeline);
        /**
         * After a jump or the loop going round: the remembered notes that sound
         * here, that the host did not strike again (not every host chases notes),
         * play on, and stop where they were seen ending. Not once the host is
         * seen chasing notes itself.
         */
        void chaseRemembered (const LineScore& score, double ppq, double nowTimeline);
        /** Lets go of the notes struck by chaseRemembered that end before [ppq]. */
        void releaseChased (double ppq);
        /** [ownNote]: started by a note of its own key, rather than by a held note going on into it. */
        void startLine (const LineScore& score, int line, const LineTake& take, double barPpq, int note, bool ownNote, double nowTimeline);
        void releaseNote (int key, double ppq);
        void scheduleSuccessors (double blockEndTimeline);
        void cutAt (Voice& v, std::int64_t frame);
        /** Whether a held note will take this line on to the next line of its block. */
        bool leadsOn (const Voice& v) const;
        /** Lets everything that sounds fade out quickly, whatever the host's clock does next. */
        void detachAll (double outputTimeline);
        /** Cuts [v] loose from the timeline at [outputTimeline]: it fades out from there on its own, or stops when it does not sound there. */
        void fadeOutAlone (Voice& v, double outputTimeline);
        /**
         * The lines that play from an older score go over to the same line of
         * [score] where they are: the old take fades out in a voice of its own
         * while the new one fades in. A line the new score no longer has plays on.
         */
        void takeOver (const LineScore& score, double outputTimeline);
        void render (Voice& v, double blockStartTimeline, float* const* out, int channels, int frames);
        double barAtOrAfter (double ppq) const;
        double timeline (double ppq) const { return ppq * samplesPerBeat; }
        std::int64_t frameOf (const Voice& v, double timelineSamples) const;
        void publishNow (double outputTimeline);

        std::array<Voice, maxVoices> voices {};
        std::array<bool, 128> held {};
        /** Where the notes struck by chaseRemembered end; -1: none. */
        std::array<double, 128> chasedEnd {};
        int chasedCount = 0;
        /**
         * The host was seen chasing a note itself, when play starts or when the
         * loop goes round: what it leaves out there is muted, not forgotten by it.
         * Some hosts chase notes only when play starts.
         */
        bool chasesOnStart = false, chasesOnLoop = false;
        /** The block follows the loop going round, rather than play starting or a jump. */
        bool loopCameRound = false;
        std::uint32_t blockCount = 0;
        double rate = 48'000.0;
        int latency = 0;
        int fade = 384;
        double samplesPerBeat = 24'000.0;
        HostTransport host;
        bool wasPlaying = false;
        bool firstBlock = true;
        double expectedPpq = 0.0;
        /** When the host stands still, notes still play: on a clock of our own. */
        double freeClock = 0.0;
        std::atomic<std::uint64_t> oldestInUse { 0 };
        std::atomic<int> nowLine { -1 }, nowSyllable { -1 }, nowSlot { 0 }, nowWaiting { -1 };
        std::atomic<bool> nowOnBar { false };
    };
}
