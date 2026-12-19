#include "render/Renderer.h"

#include "render/Clarity.h"
#include "render/Excitation.h"
#include "score/Scale.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace rv
{
    Arrangement arranger::arrange (const Song& song, const Lyrics& lyrics)
    {
        Arrangement out;
        int bar = 0;
        /* the first tick after the previous line's last syllable has had one slot, counted from this line's start */
        std::optional<int> previousEndTick;
        for (std::size_t i = 0; i < song.lines.size(); ++i)
        {
            const auto& line = song.lines[i];
            ArrangedLine arranged;
            arranged.index = static_cast<int> (i);
            arranged.lyric = lyrics.line (line.text);
            arranged.syllables = arranged.lyric.syllables();
            arranged.preset = &FlowPreset::byId (line.flow.value_or (song.flow));
            const int perSlot = ticks::perSlot (arranged.preset->slotsPerBar());
            const int firstFree = previousEndTick ? floorDiv (*previousEndTick + perSlot - 1, perSlot) : INT_MIN;
            arranged.placement = flowPlacer::place (arranged.syllables, *arranged.preset, song.bpm, line.bars, line.locks, firstFree);
            arranged.startBar = bar;
            if (! arranged.placement.placed.empty())
                previousEndTick = (arranged.placement.placed.back().slot + 1) * perSlot - arranged.placement.bars * ticks::bar;
            else
                previousEndTick.reset();
            bar += arranged.placement.bars;
            out.lines.push_back (std::move (arranged));
        }
        out.bars = std::max (bar, 1);
        return out;
    }

    namespace renderer
    {
        namespace
        {
            /**
             * In a loop the song's first sound follows its last one: the last syllable
             * stops 10 ms before the first consonant of the next time round, so the two
             * never sound at once.
             */
            TimedPhones endBeforeTheLoopComesAround (const TimedPhones& phones, std::int64_t loopFrames, double rate)
            {
                const auto limit = loopFrames + std::min<std::int64_t> (0, phones.front().start) - static_cast<std::int64_t> (rate) / 100;
                TimedPhones out;
                for (auto p : phones)
                {
                    if (p.start >= limit)
                        continue;
                    if (p.end > limit)
                        p.end = limit;
                    out.push_back (p);
                }
                return out;
            }

            Channels fold (const VocalTake& take, const Channels& sources)
            {
                Channels out (sources.size(), std::vector<float> (static_cast<std::size_t> (take.loopFrames), 0.0f));
                for (std::size_t c = 0; c < sources.size(); ++c)
                    for (std::size_t i = 0; i < sources[c].size(); ++i)
                    {
                        auto at = (take.origin + static_cast<std::int64_t> (i)) % take.loopFrames;
                        if (at < 0)
                            at += take.loopFrames;
                        out[c][static_cast<std::size_t> (at)] += sources[c][i];
                    }
                return out;
            }
        }

        double hz (double midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); }

        double pitchAt (const TimedPhones& phones, std::int64_t frame)
        {
            int lo = 0;
            int hi = static_cast<int> (phones.size()) - 1;
            int found = 0;
            while (lo <= hi)
            {
                const int mid = (lo + hi) / 2;
                if (phones[static_cast<std::size_t> (mid)].start <= frame)
                {
                    found = mid;
                    lo = mid + 1;
                }
                else
                    hi = mid - 1;
            }
            return phones[static_cast<std::size_t> (found)].pitchHz;
        }

        std::function<double (std::int64_t)> noiseTrack (const TimedPhones& phones, double rate)
        {
            auto parts = std::make_shared<std::vector<excitation::Part>>();
            for (const auto& p : phones)
                for (const auto& part : excitation::carrier (p.ph, static_cast<double> (p.start), static_cast<double> (p.end), rate))
                    parts->push_back (part);
            return [parts] (std::int64_t frame) {
                /* the last part that starts at or before the frame; in a gap the carrier stays as it was */
                const auto after = std::upper_bound (parts->begin(), parts->end(), static_cast<double> (frame),
                    [] (double f, const excitation::Part& part) { return f < part.start; });
                if (after == parts->begin())
                    return 0.0;
                return std::prev (after)->noise;
            };
        }

        std::vector<FrameRange> syllableRanges (const TimedPhones& phones, bool lineEnds)
        {
            std::vector<int> order;
            std::map<int, FrameRange> ranges;
            for (const auto& p : phones)
            {
                if (lineEnds ? ! p.lineEnd : ! p.lineStart)
                    continue;
                auto found = ranges.find (p.syllable);
                if (found == ranges.end())
                {
                    order.push_back (p.syllable);
                    ranges[p.syllable] = { p.start, p.end };
                }
                else
                    found->second.last = p.end;
            }
            std::vector<FrameRange> out;
            for (auto s : order)
                out.push_back (ranges[s]);
            return out;
        }

        void stutter (std::vector<float>& x, std::int64_t origin, const TimedPhones& phones, const std::vector<std::pair<int, int>>& stutters, double bpm, double rate,
            bool beforeNext)
        {
            const int fade = static_cast<int> (rate) / 500;
            for (const auto& [syllable, repeats] : stutters)
            {
                const auto first = std::find_if (phones.begin(), phones.end(), [s = syllable] (const TimedPhone& p) { return p.syllable == s; });
                if (first == phones.end())
                    continue;
                int slice = static_cast<int> ((repeats <= 2 ? 0.25 : 0.125) * 60.0 / bpm * rate);
                if (beforeNext)
                {
                    const auto next = std::find_if (phones.begin(), phones.end(), [s = syllable] (const TimedPhone& p) { return p.syllable > s; });
                    if (next != phones.end())
                        slice = std::min (slice, static_cast<int> ((next->start - first->start) / repeats));
                    if (slice <= 2 * fade)
                        continue;
                }
                const auto start = static_cast<int> (first->start - origin);
                if (start < 0 || start + slice * repeats >= static_cast<int> (x.size()))
                    continue;
                const std::vector<float> source (x.begin() + start, x.begin() + start + slice);
                for (int r = 0; r < repeats; ++r)
                    for (int i = 0; i < slice; ++i)
                    {
                        const float w = std::min ({ 1.0f, static_cast<float> (i) / static_cast<float> (fade), static_cast<float> (slice - i) / static_cast<float> (fade) });
                        x[static_cast<std::size_t> (start + r * slice + i)] = source[static_cast<std::size_t> (i)] * w;
                    }
            }
        }

        namespace
        {
            double rms (const Channels& channels)
            {
                double sum = 0.0;
                std::size_t count = 0;
                for (const auto& c : channels)
                {
                    for (auto v : c)
                        sum += static_cast<double> (v) * v;
                    count += c.size();
                }
                return count > 0 ? std::sqrt (sum / static_cast<double> (count)) : 0.0;
            }

            /** [wet] at [amount] over [dry] at [dryGain] times the rest; a mono [dry] goes to both sides of a stereo [wet]. */
            Channels blend (const Channels& dry, Channels wet, double amount, double dryGain)
            {
                for (std::size_t c = 0; c < wet.size(); ++c)
                {
                    const auto& d = dry[std::min (c, dry.size() - 1)];
                    for (std::size_t i = 0; i < wet[c].size(); ++i)
                    {
                        const double under = i < d.size() ? d[i] : 0.0f;
                        wet[c][i] = static_cast<float> (wet[c][i] * amount + under * dryGain * (1.0 - amount));
                    }
                }
                return wet;
            }
        }

        Channels effects (Channels voice, const FxContext& context, const Song& song)
        {
            auto ctx = context;
            ctx.key = song.key;
            const auto& robot = robotPresets::robot (song.effect);
            auto out = robot.apply (voice, ctx);
            if (song.robotMix < 1.0 && (robot.effect != nullptr || robot.stereo != nullptr))
            {
                /* the robot evens out its level; the bare voice joins it at that level */
                const double dryLevel = rms (voice);
                /* measured before the call: the order of its arguments is up to the compiler, and clang moves [out] away first */
                const double dryGain = dryLevel > 1e-9 ? rms (out) / dryLevel : 1.0;
                out = blend (voice, std::move (out), song.robotMix, dryGain);
            }

            const auto& motion = robotPresets::motion (song.motion);
            auto moved = motion.apply (out, ctx);
            if (song.motionDepth < 1.0 && (motion.effect != nullptr || motion.stereo != nullptr))
                moved = blend (out, std::move (moved), song.motionDepth, 1.0);

            auto roomContext = ctx;
            roomContext.spaceTime = song.spaceTime;
            roomContext.key = song.key;
            auto room = robotPresets::space (song.space).apply (moved, roomContext);
            if (std::abs (song.spaceMix - 1.0) > 1e-9)
                /* a room returns the voice plus what it adds: scale what it adds */
                room = blend (moved, std::move (room), song.spaceMix, 1.0);
            return room;
        }

        void normalise (std::vector<std::vector<float>*> channels)
        {
            float peak = 0.0f;
            for (const auto* x : channels)
                for (auto v : *x)
                    peak = std::max (peak, std::abs (v));
            if (peak > 1e-6f)
            {
                const float g = peakLevel / peak;
                for (auto* x : channels)
                    for (auto& v : *x)
                        v *= g;
            }
        }

        VocalTake render (const Song& song, const Arrangement& arrangement, const VoiceEngine& engine, double sampleRate)
        {
            const TimingPlanner planner (sampleRate);
            const auto& voices = engine.voices();
            const auto voice = std::find_if (voices.begin(), voices.end(), [&] (const VoiceInfo& v) { return v.id == song.voice; });
            int note = 48;
            if (song.note)
                note = *song.note;
            else if (voice != voices.end())
                /* the voice's own note goes into the key; a note chosen for the song stays */
                note = scale::nearest (voice->note, song.key);

            std::vector<TimingPlanner::Settings> settings;
            for (const auto& line : arrangement.lines)
            {
                settings.push_back ({ song.bpm,
                    song.swing.value_or (line.preset->swing),
                    line.preset->offsetMs,
                    song.gate.value_or (line.preset->gate),
                    song.feel,
                    {} });
                if (static_cast<std::size_t> (line.index) < song.lines.size())
                    settings.back().holds = song.lines[static_cast<std::size_t> (line.index)].holds;
            }

            int syllableBase = 0;
            int wordBase = 0;
            std::vector<std::pair<int, int>> stutters;
            auto lineEnd = noFrame;
            TimedPhones phones;
            for (std::size_t i = 0; i < arrangement.lines.size(); ++i)
            {
                const auto& line = arrangement.lines[i];
                const SongLine* songLine = static_cast<std::size_t> (line.index) < song.lines.size() ? &song.lines[static_cast<std::size_t> (line.index)] : nullptr;
                const std::map<int, int> notes = songLine != nullptr ? songLine->notes : std::map<int, int> {};
                if (songLine != nullptr)
                    for (const auto& [syllable, repeats] : songLine->stutters)
                        stutters.emplace_back (syllableBase + syllable, repeats);
                /* where the next line would start on its own: this line makes way for it */
                auto nextStarts = endOfTime;
                if (i + 1 < arrangement.lines.size())
                {
                    const auto& next = arrangement.lines[i + 1];
                    const auto plan = planner.plan (next.syllables, next.placement, next.startTick(), settings[i + 1], 0, 0, noFrame, endOfTime, [] (int) { return 0.0; });
                    if (! plan.empty())
                        nextStarts = plan.front().start;
                }
                const auto planned = planner.plan (line.syllables, line.placement, line.startTick(), settings[i], syllableBase, wordBase, lineEnd, nextStarts,
                    [&] (int syllable) {
                        const auto found = notes.find (syllable);
                        return hz (note + (found != notes.end() ? found->second : 0));
                    });
                syllableBase += static_cast<int> (line.syllables.size());
                wordBase += static_cast<int> (line.lyric.words.size());
                if (! planned.empty())
                    lineEnd = planned.back().end;
                phones.insert (phones.end(), planned.begin(), planned.end());
            }

            const auto loopFrames = ticks::loopFrames (arrangement.bars * 4, song.bpm, sampleRate);
            VocalTake take;
            take.loopFrames = loopFrames;
            take.bpm = song.bpm;
            take.bars = arrangement.bars;
            if (phones.empty())
            {
                take.dry.assign (static_cast<std::size_t> (loopFrames), 0.0f);
                take.channels = { take.dry };
                return take;
            }
            auto timed = endBeforeTheLoopComesAround (phones, loopFrames, sampleRate);
            for (auto& p : timed)
                p.key = song.key;
            const int seed = javaHash (song.id);
            const auto rendered = engine.render (timed, song.voice, sampleRate, seed);
            /* room before the voice for reverse swells and after it for what rings on; both fold into the loop */
            const auto rate = static_cast<std::int64_t> (sampleRate);
            const std::int64_t lead = song.space != "none" || song.motion != "none" ? rate : 0;
            const std::int64_t ringOut = song.space != "none" ? static_cast<std::int64_t> (static_cast<double> (rate * 4) * std::max (1.0, song.spaceTime)) : rate / 2;
            std::vector<float> dry (static_cast<std::size_t> (lead) + rendered.samples.size() + static_cast<std::size_t> (ringOut), 0.0f);
            std::copy (rendered.samples.begin(), rendered.samples.end(), dry.begin() + lead);
            const auto start = rendered.origin - lead;
            if (voice == voices.end() || voice->clarity)
                clarity::apply (dry, start, timed, sampleRate);
            /* the vowels come up a moment after their step, as the voice and its filters do: the take starts that much earlier */
            const auto origin = start - onsets::latency (dry, start, timed, sampleRate);
            if (! stutters.empty())
                stutter (dry, origin, timed, stutters, song.bpm, sampleRate);

            FxContext ctx;
            ctx.rate = sampleRate;
            ctx.bpm = song.bpm;
            ctx.origin = origin;
            ctx.seed = seed;
            ctx.lineEnds = syllableRanges (timed, true);
            ctx.lineStarts = syllableRanges (timed, false);
            ctx.noise = noiseTrack (timed, sampleRate);
            ctx.pitch = [timed] (std::int64_t frame) { return pitchAt (timed, frame); };
            auto channels = effects ({ dry }, ctx, song);
            normalise ({ &dry });
            std::vector<std::vector<float>*> all;
            for (auto& c : channels)
                all.push_back (&c);
            normalise (all);

            take.channels = std::move (channels);
            take.dry = std::move (dry);
            take.origin = origin;
            take.phones = timed;
            return take;
        }

        Channels loop (const VocalTake& take, bool dry)
        {
            auto out = fold (take, dry ? Channels { take.dry } : take.channels);
            std::vector<std::vector<float>*> all;
            for (auto& c : out)
                all.push_back (&c);
            normalise (all);
            return out;
        }

        std::pair<Channels, Channels> preview (const VocalTake& take)
        {
            auto looped = fold (take, take.channels);
            const auto n = static_cast<std::size_t> (std::max<std::int64_t> (static_cast<std::int64_t> (take.channels[0].size()), take.loopFrames - take.origin));
            Channels once;
            for (const auto& c : take.channels)
            {
                auto copy = c;
                copy.resize (n, 0.0f);
                once.push_back (std::move (copy));
            }
            std::vector<std::vector<float>*> all;
            for (auto& c : looped)
                all.push_back (&c);
            for (auto& c : once)
                all.push_back (&c);
            normalise (all);
            return { std::move (looped), std::move (once) };
        }
    }
}
