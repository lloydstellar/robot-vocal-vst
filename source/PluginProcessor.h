#pragma once

#include "engine/HostParameters.h"
#include "engine/RenderWorker.h"
#include "engine/SongState.h"
#include "beats/Beats.h"
#include "play/LinePlayer.h"

#include <juce_audio_processors/juce_audio_processors.h>

/**
 * Robot Vocal as an instrument: typed lyrics, rendered line by line in the
 * background at the host's tempo, played when MIDI notes ask for a line.
 */
class PluginProcessor : public juce::AudioProcessor,
                        private juce::ValueTree::Listener,
                        private juce::Timer
{
public:
    PluginProcessor();
    ~PluginProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** What the user sets: lyrics, flow, voice, effects. Message thread only. */
    juce::ValueTree& song() { return state; }

    juce::AudioProcessorValueTreeState parameters;

    std::shared_ptr<const rv::LineScore> score() const { return scores.current(); }
    bool rendering() const { return worker.busy(); }

    /** What the host does, as last seen by the audio thread. */
    struct HostView
    {
        bool playing = false;
        double bpm = 120.0;
        double ppq = 0.0;
    };

    HostView host() const { return { hostPlaying.load(), hostBpm.load(), hostPpq.load() }; }

    /** What plays now: the line the host's notes play, or while PREVIEW runs the line it plays. */
    rv::LinePlayer::Now now() const { return previewWanted.load() ? previewPlayer.now() : player.now(); }

    /**
     * PREVIEW: the song played as its MIDI clip would play it, at the host's
     * tempo and round and round, on a clock of the plugin's own, so a flow can
     * be heard without dragging the clip again, with the example beat of the
     * flow under it. It stops when the host plays.
     */
    void setPreview (bool on) { previewWanted = on; }
    bool previewing() const { return previewWanted.load(); }

    const rv::Lyrics& lyrics() const { return *lyricsParser; }

    /** Whether eSpeak NG can read its data inside the plug-in: without it the ESPEAK NG voices are silent. */
    bool espeakReady() const { return espeakFound; }

    static constexpr double latencySeconds = 0.150;

private:
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void timerCallback() override;
    void requestRender();
    void renderPreview (juce::AudioBuffer<float>& buffer, double bpm);
    void copyMemoryOut();
    void adoptRestoredMemory();
    std::vector<rv::NoteMemory::Entry> memorySnapshot() const;

    std::shared_ptr<const rv::Lyrics> lyricsParser;
    bool espeakFound = false;
    juce::ValueTree state;
    ScoreStore scores;
    RenderWorker worker;
    /* the song's settings as the host's parameters */
    hostParameters::Link hostLink;
    rv::LinePlayer player;
    std::vector<rv::MidiNote> notes;
    std::atomic<float>* level = nullptr;

    /* PREVIEW, on the audio thread: its own player, and the clip's time in quarter notes, which only goes forward */
    rv::LinePlayer previewPlayer;
    rv::beats::BeatPlayer beatPlayer;
    /* the example beat of the song's flow and its swing, set by the message thread */
    std::atomic<const rv::beats::BeatPattern*> beatPattern { &rv::beats::BeatPattern::all().front() };
    std::atomic<double> beatSwing { 0.5 };
    std::vector<rv::MidiNote> previewNotes;
    std::atomic<bool> previewWanted { false };
    bool previewRunning = false;
    double previewBeat = 0.0;

    std::atomic<double> hostBpm { 120.0 }, hostPpq { 0.0 };
    std::atomic<bool> hostPlaying { false };
    std::atomic<double> preparedRate { 0.0 };
    std::atomic<int> baseKeyCache { 36 };
    bool renderWanted = true;
    /* a loaded state changes the song without the user changing it */
    bool loadingState = false;
    double changedAt = 0.0;
    /* how long to wait after the last change before rendering it */
    double settleMs = 0.0;
    double lastSeenBpm = 0.0;
    std::mutex requestMutex;
    std::optional<rv::ScoreRequest> lastRequest;

    /* the note memory, copied out of the audio thread under a sequence lock */
    std::atomic<std::uint32_t> memorySequence { 0 };
    std::array<rv::NoteMemory::Entry, rv::NoteMemory::capacity> memoryCopy {};
    std::atomic<int> memoryCopyCount { 0 };
    std::uint32_t memorySeen = 0;
    /* and back in, after a state is loaded */
    juce::SpinLock restoreLock;
    std::vector<rv::NoteMemory::Entry> restoredMemory;
    std::atomic<bool> memoryToRestore { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
