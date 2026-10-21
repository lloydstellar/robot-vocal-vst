#pragma once

#include "play/LineScore.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <mutex>
#include <optional>

/**
 * The rendered scores the audio thread may play. The newest one is handed to
 * the audio thread as a plain pointer; older ones stay alive until no line
 * still plays from them.
 */
class ScoreStore
{
public:
    void publish (std::shared_ptr<rv::LineScore> score);

    /** For the audio thread: the newest score, or null before the first render. */
    const rv::LineScore* latest() const { return newest.load(); }

    /** For the panel. */
    std::shared_ptr<const rv::LineScore> current() const;

    /** Frees scores older than [oldestInUse] that are not the newest. */
    void collect (std::uint64_t oldestInUse);

    void clear();

private:
    mutable std::mutex mutex;
    std::vector<std::shared_ptr<const rv::LineScore>> alive;
    std::atomic<const rv::LineScore*> newest { nullptr };
    std::uint64_t generation = 0;
};

/**
 * Renders the score on a thread of its own whenever the lyrics, a setting,
 * the tempo or the sample rate change. A newer request makes the render that
 * runs stop; the score playing now goes on until the new one is ready.
 */
class RenderWorker : private juce::Thread
{
public:
    RenderWorker (std::shared_ptr<const rv::Lyrics> lyrics, ScoreStore& store);
    ~RenderWorker() override;

    void request (rv::ScoreRequest request);

    /** True from a request until its score is published. */
    bool busy() const { return pending.load() || rendering.load(); }

    /** Waits until no render is pending or running, for an offline export; false when it timed out. */
    bool waitUntilIdle (int milliseconds) const;

    /** The tempo and rate of the last request. */
    double requestedBpm() const { return lastBpm.load(); }
    double requestedRate() const { return lastRate.load(); }

    /** How long the last render took, in milliseconds. */
    double lastRenderMs() const { return renderMs.load(); }

private:
    void run() override;

    rv::LineRenderer renderer;
    ScoreStore& store;
    std::mutex mutex;
    std::optional<rv::ScoreRequest> next;
    juce::WaitableEvent wake;
    std::atomic<bool> pending { false }, rendering { false };
    std::atomic<double> lastBpm { 0.0 }, lastRate { 0.0 }, renderMs { 0.0 };
};
