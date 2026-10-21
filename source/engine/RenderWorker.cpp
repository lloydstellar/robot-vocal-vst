#include "RenderWorker.h"

#include "LiveClip.h"

void ScoreStore::publish (std::shared_ptr<rv::LineScore> score)
{
    const std::scoped_lock lock (mutex);
    score->generation = ++generation;
    alive.push_back (score);
    newest = score.get();
}

std::shared_ptr<const rv::LineScore> ScoreStore::current() const
{
    const std::scoped_lock lock (mutex);
    return alive.empty() ? nullptr : alive.back();
}

void ScoreStore::collect (std::uint64_t oldestInUse)
{
    const std::scoped_lock lock (mutex);
    const auto* keep = newest.load();
    std::erase_if (alive, [&] (const auto& s) { return s.get() != keep && s->generation < oldestInUse; });
}

void ScoreStore::clear()
{
    const std::scoped_lock lock (mutex);
    newest = nullptr;
    alive.clear();
}

RenderWorker::RenderWorker (std::shared_ptr<const rv::Lyrics> lyrics, ScoreStore& s)
    : juce::Thread ("Robot Vocal render"), renderer (std::move (lyrics), rv::VoiceRegistry::standard()), store (s)
{
    startThread (juce::Thread::Priority::low);
}

RenderWorker::~RenderWorker()
{
    signalThreadShouldExit();
    wake.signal();
    stopThread (10'000);
}

void RenderWorker::request (rv::ScoreRequest r)
{
    {
        const std::scoped_lock lock (mutex);
        lastBpm = r.bpm;
        lastRate = r.sampleRate;
        next = std::move (r);
        pending = true;
    }
    wake.signal();
}

bool RenderWorker::waitUntilIdle (int milliseconds) const
{
    const auto until = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (milliseconds);
    while (busy())
    {
        if (juce::Time::getMillisecondCounter() > until)
            return false;
        juce::Thread::sleep (2);
    }
    return true;
}

void RenderWorker::run()
{
    while (! threadShouldExit())
    {
        std::optional<rv::ScoreRequest> job;
        {
            const std::scoped_lock lock (mutex);
            job.swap (next);
            if (job)
            {
                rendering = true;
                pending = false;
            }
        }
        if (! job)
        {
            wake.wait (500);
            continue;
        }
        const auto started = juce::Time::getMillisecondCounterHiRes();
        auto score = renderer.render (*job, [this] { return threadShouldExit() || pending.load(); });
        if (score != nullptr)
        {
            /* the notes of the MIDI clip, for PREVIEW: line n as key n */
            const auto clip = liveClip::arrange (*score, 0);
            for (const auto& n : clip.notes)
                score->songNotes.push_back ({ n.key, n.start, n.end });
            score->loopStart = clip.loopStart;
            score->loopEnd = clip.loopEnd;
            store.publish (std::move (score));
            renderMs = juce::Time::getMillisecondCounterHiRes() - started;
        }
        rendering = false;
    }
}
