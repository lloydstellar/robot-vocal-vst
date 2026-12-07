#include "play/LineScore.h"

#include "render/Clarity.h"
#include "render/Renderer.h"
#include "score/Scale.h"
#include "text/TextUtil.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <thread>

namespace rv
{
    LyricLines splitIntoLines (const std::string& lyrics)
    {
        LyricLines out;
        int block = 0;
        bool blank = false;
        for (const auto& line : splitLines (lyrics))
        {
            if (isBlank (line))
            {
                blank = true;
                continue;
            }
            if (blank && ! out.texts.empty())
                ++block;
            blank = false;
            out.texts.push_back (line);
            out.blocks.push_back (block);
        }
        return out;
    }

    namespace
    {
        /** Silence below this level is cut from the end of a take. */
        constexpr float silent = 1e-5f;

        struct PlannedLine
        {
            std::vector<Syllable> syllables;
            const FlowPreset* preset = nullptr;
            const SongLine* overrides = nullptr;
            TimingPlanner::Settings settings;
            LinePlacement withPickup;
            LinePlacement onBar;

            bool hasPickup() const { return withPickup.pickupSlots() > 0; }
        };

        struct Job
        {
            int line = 0;
            bool pickup = true;
            const LinePlacement* placement = nullptr;
            std::int64_t nextStarts = endOfTime;
            bool nextKeepsPickup = true;
            std::shared_ptr<LineTake> take;
        };

        /** The first slot the next line may use after [placement], counted from the next line's bar line. */
        int firstFreeAfter (const LinePlacement& placement, int nextSlotsPerBar)
        {
            if (placement.placed.empty())
                return INT_MIN;
            const int perSlot = ticks::perSlot (placement.slotsPerBar);
            const int endTick = (placement.placed.back().slot + 1) * perSlot - placement.bars * ticks::bar;
            const int nextPerSlot = ticks::perSlot (nextSlotsPerBar);
            return floorDiv (endTick + nextPerSlot - 1, nextPerSlot);
        }

        int pitchNote (const Song& song, const VoiceRegistry& voices)
        {
            if (song.note)
                return *song.note;
            /* the voice's own note goes into the key; a note chosen for the song stays */
            if (const auto* info = voices.info (song.voice))
                return scale::nearest (info->note, song.key);
            return 48;
        }

        LineTake renderTake (const ScoreRequest& request,
            const VoiceRegistry& voices,
            const PlannedLine& line,
            const LinePlacement& placement,
            std::int64_t nextStarts,
            int seed)
        {
            const auto& song = request.song;
            const double rate = request.sampleRate;
            LineTake take;
            take.bars = placement.bars;
            take.slotsPerBar = placement.slotsPerBar;
            take.pickupSlots = placement.pickupSlots();
            take.gate = line.settings.gate;

            const int note = pitchNote (song, voices);
            const std::map<int, int> notes = line.overrides != nullptr ? line.overrides->notes : std::map<int, int> {};
            const TimingPlanner planner (rate);
            auto phones = planner.plan (line.syllables, placement, 0, line.settings, 0, 0, noFrame, nextStarts, [&] (int syllable) {
                const auto found = notes.find (syllable);
                return renderer::hz (note + (found != notes.end() ? found->second : 0));
            });
            for (auto& p : phones)
                p.key = song.key;
            if (phones.empty())
            {
                take.channels = { {} };
                return take;
            }

            const auto rendered = voices.engineFor (song.voice).render (phones, song.voice, rate, seed);
            const auto r = static_cast<std::int64_t> (rate);
            const std::int64_t lead = song.space != "none" || song.motion != "none" ? r : 0;
            const std::int64_t ringOut = song.space != "none" ? static_cast<std::int64_t> (static_cast<double> (r * 4) * std::max (1.0, song.spaceTime)) : r / 2;
            std::vector<float> dry (static_cast<std::size_t> (lead) + rendered.samples.size() + static_cast<std::size_t> (ringOut), 0.0f);
            std::copy (rendered.samples.begin(), rendered.samples.end(), dry.begin() + lead);
            const auto start = rendered.origin - lead;
            clarity::apply (dry, start, phones, rate);
            /* the vowels come up a moment after their step: the take starts that much earlier */
            const auto latency = onsets::latency (dry, start, phones, rate);
            const auto origin = start - latency;
            if (line.overrides != nullptr && ! line.overrides->stutters.empty())
            {
                std::vector<std::pair<int, int>> stutters (line.overrides->stutters.begin(), line.overrides->stutters.end());
                renderer::stutter (dry, origin, phones, stutters, request.bpm, rate, request.stuttersFit);
            }

            FxContext ctx;
            ctx.rate = rate;
            ctx.bpm = request.bpm;
            ctx.origin = origin;
            ctx.seed = seed;
            ctx.lineEnds = renderer::syllableRanges (phones, true);
            ctx.lineStarts = renderer::syllableRanges (phones, false);
            ctx.noise = renderer::noiseTrack (phones, rate);
            ctx.pitch = [phones] (std::int64_t frame) { return renderer::pitchAt (phones, frame); };
            auto channels = renderer::effects ({ std::move (dry) }, ctx, song);

            /* the end of a ring-out is mostly silence; keep what can be heard */
            std::size_t used = 0;
            for (const auto& c : channels)
                for (std::size_t i = c.size(); i > used; --i)
                    if (std::abs (c[i - 1]) > silent)
                    {
                        used = i;
                        break;
                    }
            const auto voiceEnd = phones.back().end - latency;
            used = std::max (used, static_cast<std::size_t> (std::clamp<std::int64_t> (voiceEnd - origin, 0, static_cast<std::int64_t> (channels[0].size()))));
            for (auto& c : channels)
                c.resize (used);
            for (const auto& c : channels)
                for (auto v : c)
                    take.peak = std::max (take.peak, std::abs (v));

            take.origin = origin;
            take.firstSound = phones.front().start - latency;
            take.voiceEnd = voiceEnd;
            take.channels = std::move (channels);
            for (const auto& placed : placement.placed)
            {
                const auto& syllable = line.syllables[static_cast<std::size_t> (placed.syllable)];
                TakeSyllable s { syllable.text, placed.slot, placed.length, syllable.stress != Stress::none, endOfTime, 0, noFrame, placed.syllable,
                    syllable.pause.has_value() || &placed == &placement.placed.back() };
                for (const auto& p : phones)
                {
                    if (p.syllable != placed.syllable)
                        continue;
                    s.start = std::min (s.start, p.start - latency);
                    s.end = std::max (s.end, p.end - latency);
                    if (p.vowel)
                        s.vowelStart = p.start - latency;
                }
                take.syllables.push_back (s);
            }
            return take;
        }
    }

    LineRenderer::LineRenderer (std::shared_ptr<const Lyrics> l, std::shared_ptr<const VoiceRegistry> v)
        : lyrics (std::move (l)), voices (std::move (v))
    {
    }

    std::shared_ptr<LineScore> LineRenderer::render (const ScoreRequest& request, const std::function<bool()>& cancelled) const
    {
        const auto& song = request.song;
        const auto split = splitIntoLines (request.lyrics);
        const auto count = split.texts.size();

        /* where the syllables of every line go, with and without a pickup */
        std::vector<PlannedLine> planned (count);
        for (std::size_t i = 0; i < count; ++i)
        {
            auto& p = planned[i];
            p.overrides = i < song.lines.size() ? &song.lines[i] : nullptr;
            p.syllables = lyrics->line (split.texts[i]).syllables();
            p.preset = &FlowPreset::byId (p.overrides != nullptr && p.overrides->flow ? *p.overrides->flow : song.flow);
            p.settings = { request.bpm, song.swing.value_or (p.preset->swing), p.preset->offsetMs, song.gate.value_or (p.preset->gate), song.feel, {} };
            if (p.overrides != nullptr)
                p.settings.holds = p.overrides->holds;
            const std::optional<int> bars = request.oneBarLines ? std::optional<int> (1) : p.overrides != nullptr ? p.overrides->bars : std::nullopt;
            const std::map<int, int> locks = p.overrides != nullptr ? p.overrides->locks : std::map<int, int> {};
            /*
             * The line on its bar line. Syllables moved into the pickup leave the
             * flow no room before the bar line, so the moves give way first; more
             * bars only when the syllables do not fit.
             */
            const auto onTheBar = [&] (std::optional<int> barsWanted) {
                auto placed = flowPlacer::place (p.syllables, *p.preset, request.bpm, barsWanted, locks, 0);
                if (placed.cost > 1e300 && ! locks.empty())
                    placed = flowPlacer::place (p.syllables, *p.preset, request.bpm, barsWanted, {}, 0);
                if (placed.cost > 1e300)
                    placed = flowPlacer::place (p.syllables, *p.preset, request.bpm, std::nullopt, {}, 0);
                return placed;
            };
            p.withPickup = flowPlacer::place (p.syllables, *p.preset, request.bpm, bars, locks, INT_MIN);
            /* the same bars without the pickup; a song without pickups has only this take */
            p.onBar = p.hasPickup() ? onTheBar (p.withPickup.bars) : p.withPickup;
            if (! request.pickups)
                p.withPickup = p.onBar;
        }

        auto nextOf = [&] (std::size_t i) -> int {
            return i + 1 < count && split.blocks[i + 1] == split.blocks[i] ? static_cast<int> (i + 1) : -1;
        };

        /* every take, and where the line after it in its block starts */
        const TimingPlanner planner (request.sampleRate);
        std::vector<Job> jobs;
        for (std::size_t i = 0; i < count; ++i)
            for (const bool pickup : { true, false })
            {
                if (! pickup && ! planned[i].hasPickup())
                    continue;
                Job job;
                job.line = static_cast<int> (i);
                job.pickup = pickup;
                job.placement = pickup ? &planned[i].withPickup : &planned[i].onBar;
                if (const int next = nextOf (i); next >= 0)
                {
                    const auto& n = planned[static_cast<std::size_t> (next)];
                    const bool keeps = ! n.hasPickup() || n.withPickup.placed.front().slot >= firstFreeAfter (*job.placement, n.preset->slotsPerBar());
                    job.nextKeepsPickup = keeps;
                    const auto plan = planner.plan (n.syllables, keeps ? n.withPickup : n.onBar, 0, n.settings, 0, 0, noFrame, endOfTime, [] (int) { return 0.0; });
                    if (! plan.empty())
                        job.nextStarts = ticks::frame (job.placement->bars * static_cast<double> (ticks::bar), request.bpm, request.sampleRate) + plan.front().start;
                }
                else if (const auto& first = planned.front(); i + 1 == count && first.hasPickup()
                         && first.withPickup.placed.front().slot >= firstFreeAfter (*job.placement, first.preset->slotsPerBar()))
                {
                    /* the song goes round, as the MIDI clip loops: the last line makes way for the first line's pickup */
                    const auto plan = planner.plan (first.syllables, first.withPickup, 0, first.settings, 0, 0, noFrame, endOfTime, [] (int) { return 0.0; });
                    if (! plan.empty())
                        job.nextStarts = ticks::frame (job.placement->bars * static_cast<double> (ticks::bar), request.bpm, request.sampleRate) + plan.front().start;
                }
                jobs.push_back (job);
            }

        /* the takes on as many threads as the machine has cores; each thread takes the next job left */
        std::atomic<bool> stopped { false };
        std::atomic<std::size_t> nextJob { 0 };
        const auto work = [&] {
            for (auto i = nextJob++; i < jobs.size(); i = nextJob++)
            {
                if (stopped.load() || (cancelled && cancelled()))
                {
                    stopped = true;
                    return;
                }
                auto& job = jobs[i];
                const auto& line = planned[static_cast<std::size_t> (job.line)];
                const int seed = javaHash (split.texts[static_cast<std::size_t> (job.line)]) + (job.pickup ? 0 : 1);
                job.take = std::make_shared<LineTake> (renderTake (request, *voices, line, *job.placement, job.nextStarts, seed));
                job.take->nextKeepsPickup = job.nextKeepsPickup;
            }
        };
        std::vector<std::thread> workers;
        const auto threads = std::min<std::size_t> (std::max (1u, std::thread::hardware_concurrency()), jobs.size());
        for (std::size_t t = 1; t < threads; ++t)
            workers.emplace_back (work);
        work();
        for (auto& w : workers)
            w.join();
        if (stopped)
            return nullptr;

        auto score = std::make_shared<LineScore>();
        score->bpm = request.bpm;
        score->sampleRate = request.sampleRate;
        score->pickups = request.pickups;
        score->lines.resize (count);
        float peak = 0.0f;
        for (std::size_t i = 0; i < count; ++i)
        {
            score->lines[i].text = split.texts[i];
            score->lines[i].block = split.blocks[i];
            score->lines[i].next = nextOf (i);
        }
        for (const auto& job : jobs)
        {
            auto& line = score->lines[static_cast<std::size_t> (job.line)];
            (job.pickup ? line.withPickup : line.onBar) = job.take;
            peak = std::max (peak, job.take->peak);
        }
        for (auto& line : score->lines)
            if (! line.onBar)
                line.onBar = line.withPickup;
        score->gain = peak > 1e-6f ? renderer::peakLevel / peak : 1.0f;
        return score;
    }
}
